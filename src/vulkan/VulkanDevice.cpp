#include "VulkanDevice.h"
#include "VulkanBuffer.h"
#include "VulkanTexture.h"
#include "VulkanRenderPass.h"
#include "VulkanFramebuffer.h"
#include "VulkanPipeline.h"
#include "VulkanDescriptorSetLayout.h"
#include "VulkanDescriptorSet.h"
#include "VulkanFence.h"
#include "VulkanSemaphore.h"
#include "VulkanSwapChain.h"
#include "VulkanCommandBuffer.h"
#include "VulkanSampler.h"
#include "VulkanResult.h"

#include <fstream>
#include <cstring>
#include <cstdio>
#include <vector>
#include <optional>

namespace ASH::vulkan {

namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

bool isValidationLayerAvailable() {
    uint32_t layerCount = 0;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

    for (const auto& layer : availableLayers) {
        if (std::strcmp(layer.layerName, kValidationLayer) == 0) {
            return true;
        }
    }
    return false;
}



VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
    void* userData)
{
    (void)severity;
    (void)type;
    (void)userData;
    std::fprintf(stderr, "[vulkan] %s\n", callbackData->pMessage);
    return VK_FALSE;
}

VkResult createDebugMessenger(VkInstance instance, VkDebugUtilsMessengerEXT* outMessenger) {
    auto func = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));

    if (func == nullptr)
    {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
        | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;

    return func(instance, &createInfo, nullptr, outMessenger);
}

void destroyDebugMessenger(VkInstance instance, VkDebugUtilsMessengerEXT messenger)
{
    auto func = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));

    if (func != nullptr)
    {
        func(instance, messenger, nullptr);
    }
}

bool isDiscreteGpu(const VkPhysicalDeviceProperties& props)
{
    return props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
}

std::optional<uint32_t> findGraphicsQueueFamily(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
{
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, nullptr);

    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, families.data());

    constexpr VkQueueFlags requiredFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (families[i].queueCount == 0)
            continue;

        if ((families[i].queueFlags & requiredFlags) != requiredFlags)
            continue;

        if (surface != VK_NULL_HANDLE)
        {
            VkBool32 presentSupported = VK_FALSE;

            VK_CHECK(
                vkGetPhysicalDeviceSurfaceSupportKHR(
                    physicalDevice, i, surface, &presentSupported),
                    "vkGetPhysicalDeviceSurfacSupportKHR");

            if (!presentSupported)
                continue;
        }

        return i;
    }

    return std::nullopt;
}

VkPipelineStageFlags toVkPipelineStage(ASH::PipelineStage stage)
{
    switch (stage)
    {
        case ASH::PipelineStage::ColorAttachmentOutput: return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        case ASH::PipelineStage::Transfer: return VK_PIPELINE_STAGE_TRANSFER_BIT;
        case ASH::PipelineStage::AllCommands: return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }
    return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
}

}

VulkanDevice::VulkanDevice(bool enableValidation, const ASH::SurfaceDesc& surface)
    : validationEnabled_(enableValidation)
{
    std::vector<const char*> requiredExtensions = {};

#ifdef _WIN32
    if (std::holds_alternative<ASH::Win32SurfaceDesc>(surface))
    {
        requiredExtensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
    }
#endif

    createInstance(enableValidation, requiredExtensions);
    createSurface(surface);
    selectPhysicalDevice();
    createLogicalDevice();
    m_memoryAllocator = std::make_unique<VulkanMemoryAllocator>(m_device, m_physicalDevice);
    m_memoryAllocator->setDeviceAddressEnabled(m_rtSupported);
    createDescriptorPool();
    createPipelineCache();

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VK_CHECK(vkCreateFence(m_device, &fenceInfo, nullptr, &m_deviceLostCheckFence), "vkCreateFence (device lost check)");
}

void VulkanDevice::createSurface(const ASH::SurfaceDesc& desc)
{
    if (std::holds_alternative<std::monostate>(desc))
        return;

#ifdef _WIN32
    if (const auto* win32 = std::get_if<ASH::Win32SurfaceDesc>(&desc))
    {
        VkWin32SurfaceCreateInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        info.hwnd = static_cast<HWND>(win32->hwnd);
        info.hinstance = static_cast<HINSTANCE>(win32->hinstance);

        VK_CHECK(
            vkCreateWin32SurfaceKHR(m_instance, &info, nullptr, &m_surface),
            "vkCreateWin32SurfaceKHR"
        );

        return;
    }
#endif

    throw std::runtime_error("Unsupported window system");
}

bool VulkanDevice::checkRayTracingSupport() const
{
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> ext(n);
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &n, ext.data());

    auto has = [&](const char* name) {
        for (const auto& e : ext)
            if (std::strcmp(e.extensionName, name) == 0) return true;
        return false;
    };
    if (!has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) ||
        !has(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME) ||
        !has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) ||
        !has(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME))
        return false;

    VkPhysicalDeviceBufferDeviceAddressFeatures bda{};
    bda.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{};
    as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    as.pNext = &bda;
    VkPhysicalDeviceDescriptorIndexingFeatures di{};
    di.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
    bda.pNext = &di;
    VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR cd{};
    cd.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR;
    di.pNext = &cd;
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rt{};
    rt.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
    rt.pNext = &as;
    VkPhysicalDeviceFeatures2 f2{};
    f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    f2.pNext = &rt;
    vkGetPhysicalDeviceFeatures2(m_physicalDevice, &f2);

    return rt.rayTracingPipeline && as.accelerationStructure && bda.bufferDeviceAddress &&
        di.runtimeDescriptorArray && di.shaderSampledImageArrayNonUniformIndexing &&
        di.descriptorBindingPartiallyBound && di.descriptorBindingVariableDescriptorCount &&
        cd.computeDerivativeGroupQuads;
}

void VulkanDevice::createPipelineCache()
{
    std::vector<char> cacheData;
    std::ifstream file("pipeline_cache.bin", std::ios::binary | std::ios::ate);
    if (file.is_open())
    {
        const std::streamsize size = file.tellg();
        if (size > 0)
        {
            file.seekg(0);
            cacheData.resize(size);
            file.read(cacheData.data(), size);
        }
    }

    VkPipelineCacheCreateInfo cacheInfo{};
    cacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    cacheInfo.initialDataSize = cacheData.size();
    cacheInfo.pInitialData = cacheData.empty() ? nullptr : cacheData.data();

    VK_CHECK(vkCreatePipelineCache(m_device, &cacheInfo, nullptr, &m_pipelineCache), "vkCreatePipelineCache");
}

void VulkanDevice::savePipelineCache()
{
    if (m_pipelineCache == VK_NULL_HANDLE)
        return;
    
    size_t dataSize = 0;
    vkGetPipelineCacheData(m_device, m_pipelineCache, &dataSize, nullptr);
    if (dataSize == 0)
        return;

    std::vector<char> data(dataSize);
    vkGetPipelineCacheData(m_device, m_pipelineCache, &dataSize, data.data());

    std::ofstream file("pipeline_cache.bin", std::ios::binary);
    file.write(data.data(), (std::streamsize)dataSize);
}

void VulkanDevice::createDescriptorPool()
{
    std::vector<VkDescriptorPoolSize> poolSizes = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2000 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2000 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2000 },
        { VK_DESCRIPTOR_TYPE_SAMPLER, 2000 },
    };

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 2000;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();

    VK_CHECK(vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptorPool), "vkCreateDescriptorPool");
}



VulkanDevice::~VulkanDevice()
{
    if (m_device != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(m_device);
    }

    if (m_deviceLostCheckFence != VK_NULL_HANDLE) vkDestroyFence(m_device, m_deviceLostCheckFence, nullptr);
    if (m_descriptorPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);

    for (auto& [threadId, pool] : m_commandPools)
    {
        if (pool != VK_NULL_HANDLE) vkDestroyCommandPool(m_device, pool, nullptr);
    }

    m_memoryAllocator.reset();

    savePipelineCache();
    if (m_pipelineCache != VK_NULL_HANDLE) vkDestroyPipelineCache(m_device, m_pipelineCache, nullptr);

    if (m_device != VK_NULL_HANDLE) vkDestroyDevice(m_device, nullptr);

    if (m_debugMessenger != VK_NULL_HANDLE) destroyDebugMessenger(m_instance, m_debugMessenger);
    if (m_surface != VK_NULL_HANDLE) vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
    if (m_instance != VK_NULL_HANDLE) vkDestroyInstance(m_instance, nullptr);
}

bool VulkanDevice::isDeviceLost() const
{
    VkResult result = vkGetFenceStatus(m_device, m_deviceLostCheckFence);
    return result == VK_ERROR_DEVICE_LOST;
}

void VulkanDevice::createInstance(bool enableValidation, const std::vector<const char*>& requiredExtensions)
{
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "ash-app";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "ASH";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    std::vector<const char*> extensions = { VK_KHR_SURFACE_EXTENSION_NAME };
    extensions.insert(extensions.end(), requiredExtensions.begin(), requiredExtensions.end());

    bool validationAvailable = enableValidation && isValidationLayerAvailable();

    if (validationAvailable)
    {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    if (validationAvailable)
    {
        createInfo.enabledLayerCount = 1;
        createInfo.ppEnabledLayerNames = &kValidationLayer;
    }

    VK_CHECK(vkCreateInstance(&createInfo, nullptr, &m_instance), "vkCreateInstance");

    if (validationAvailable)
    {
        VK_CHECK(createDebugMessenger(m_instance, &m_debugMessenger), "createDebugMessenger");
    }
}

void VulkanDevice::selectPhysicalDevice() {
    uint32_t deviceCount = 0;

    VK_CHECK(
        vkEnumeratePhysicalDevices(m_instance, &deviceCount, nullptr),
        "vkEnumeratePhysicalDevices"
    );

    if (deviceCount == 0)
        throw std::runtime_error("No physical device found");

    std::vector<VkPhysicalDevice> devices(deviceCount);
    VK_CHECK(
        vkEnumeratePhysicalDevices(m_instance, &deviceCount, devices.data()),
        "vlEnumeratePhysicalDevices"
    );

    for (VkPhysicalDevice candidate : devices)
    {
        auto queueFamily = findGraphicsQueueFamily(candidate, m_surface);

        if (!queueFamily.has_value())
            continue;

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(candidate, &props);

        if (m_physicalDevice == VK_NULL_HANDLE || isDiscreteGpu(props))
        {
            m_physicalDevice = candidate;
            m_graphicsQueueFamily = queueFamily.value();
        }

        if (isDiscreteGpu(props))
            break;
    }

    if (m_physicalDevice == VK_NULL_HANDLE)
    {
        throw std::runtime_error("No suitable Vulkan device found");
    }
}

void VulkanDevice::createLogicalDevice() {
    const float queuePriority = 1.0f;

    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = m_graphicsQueueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &queuePriority;

    m_rtSupported = checkRayTracingSupport();

    std::vector<const char*> deviceExtensions;

    if (m_surface != VK_NULL_HANDLE)
    {
        deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    VkPhysicalDeviceBufferDeviceAddressFeatures bdaF{};
    bdaF.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    bdaF.bufferDeviceAddress = VK_TRUE;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asF{};
    asF.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    asF.accelerationStructure = VK_TRUE;
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rtF{};
    rtF.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
    rtF.rayTracingPipeline = VK_TRUE;
    VkPhysicalDeviceDescriptorIndexingFeatures diF{};
    diF.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
    diF.runtimeDescriptorArray = VK_TRUE;
    diF.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    diF.descriptorBindingPartiallyBound = VK_TRUE;
    diF.descriptorBindingVariableDescriptorCount = VK_TRUE;
    VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR cdF{};
    cdF.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR;
    cdF.computeDerivativeGroupQuads = VK_TRUE;

    if (m_rtSupported)
    {
        deviceExtensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);
        bdaF.pNext = &asF;
        asF.pNext  = &rtF;
        rtF.pNext  = &diF;
        diF.pNext  = &cdF;
    }

    VkPhysicalDeviceFeatures features{};
    features.fragmentStoresAndAtomics = VK_TRUE;
    
    if (m_rtSupported) features.shaderSampledImageArrayDynamicIndexing = VK_TRUE;

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = 1;
    createInfo.pQueueCreateInfos = &queueInfo;
    createInfo.pEnabledFeatures = &features;
    createInfo.pNext = m_rtSupported ? &bdaF : nullptr;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();

    VK_CHECK(vkCreateDevice(m_physicalDevice, &createInfo, nullptr, &m_device), "vkCreateDevice");

    vkGetDeviceQueue(m_device, m_graphicsQueueFamily, 0, &m_graphicsQueue);
}

ASH::NativeDeviceHandles VulkanDevice::getNativeHandles() const
{
    ASH::NativeDeviceHandles h;
    h.physicalDevice = m_physicalDevice;
    h.device = m_device;
    h.graphicsQueue = m_graphicsQueue;
    h.graphicsFamily = m_graphicsQueueFamily;
    return h;
};

VkCommandPool VulkanDevice::getOrCreateCommandPool()
{
    std::thread::id thisThread = std::this_thread::get_id();
    std::lock_guard<std::mutex> lock(m_commandPoolMutex);

    auto it = m_commandPools.find(thisThread);
    if (it != m_commandPools.end())
    {
        return it->second;
    }

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = m_graphicsQueueFamily;

    VkCommandPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateCommandPool(m_device, &poolInfo, nullptr, &pool), "vkCreateCommandPool");

    m_commandPools[thisThread] = pool;
    return pool;
}

std::unique_ptr<ASH::Texture> VulkanDevice::createTexture(const ASH::TextureDesc& desc)
{
    return std::make_unique<VulkanTexture>(m_device, m_memoryAllocator.get(), desc);
}

std::unique_ptr<ASH::RenderPass> VulkanDevice::createRenderPass(const ASH::RenderPassDesc& desc)
{
    return std::make_unique<VulkanRenderPass>(m_device, desc);
}

std::unique_ptr<ASH::Framebuffer> VulkanDevice::createFramebuffer(const ASH::FramebufferDesc& desc)
{
    return std::make_unique<VulkanFramebuffer>(m_device, desc);
}

std::unique_ptr<ASH::Pipeline> VulkanDevice::createGraphicsPipeline(const ASH::GraphicsPipelineDesc& desc)
{
    return std::make_unique<VulkanPipeline>(m_device, m_pipelineCache, desc);
}

std::unique_ptr<ASH::Pipeline> VulkanDevice::createComputePipeline(const ASH::ComputePipelineDesc& desc)
{
    return std::make_unique<VulkanPipeline>(m_device, m_pipelineCache, desc);
}

std::unique_ptr<ASH::SwapChain> VulkanDevice::createSwapChain(const ASH::SwapChainDesc& desc) {
    if (m_surface == VK_NULL_HANDLE) {
        throw std::runtime_error("createSwapChain called for attachSurface()");
    }
    return std::make_unique<VulkanSwapChain>(m_device, m_physicalDevice, m_surface, m_graphicsQueueFamily, desc);
}

std::unique_ptr<ASH::Buffer> VulkanDevice::createBuffer(const ASH::BufferDesc& desc)
{
    return std::make_unique<VulkanBuffer>(m_device, m_memoryAllocator.get(), desc);
}

void VulkanDevice::submit(const ASH::SubmitInfo& info) 
{
    auto* vulkanCmd = dynamic_cast<VulkanCommandBuffer*>(info.commandBuffer);
    VkCommandBuffer cmdHandle = vulkanCmd->getHandle();

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdHandle;

    VkSemaphore waitSem;
    VkPipelineStageFlags waitStageFlags;
    if (info.waitSemaphore != nullptr)
    {
        auto* vkSem = static_cast<VulkanSemaphore*>(info.waitSemaphore);
        waitSem = vkSem->getHandle();
        waitStageFlags = toVkPipelineStage(info.waitStage);

        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &waitSem;
        submitInfo.pWaitDstStageMask = &waitStageFlags;
    }

    VkSemaphore signalSem = VK_NULL_HANDLE;
    if (info.signalSemaphore != nullptr)
    {
        signalSem = dynamic_cast<VulkanSemaphore*>(info.signalSemaphore)->getHandle();
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &signalSem;
    }

    VkFence fenceHandle = VK_NULL_HANDLE;
    if (info.signalFence != nullptr)
    {
        fenceHandle = dynamic_cast<VulkanFence*>(info.signalFence)->getHandle();
    }

    VK_CHECK(vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, fenceHandle), "vkQueueSubmit");
}

void VulkanDevice::waitIdle()
{
    vkDeviceWaitIdle(m_device);
}

std::unique_ptr<ASH::Sampler> VulkanDevice::createSampler(const ASH::SamplerDesc& desc)
{
    return std::make_unique<VulkanSampler>(m_device, desc);
}

std::unique_ptr<ASH::DescriptorSetLayout> VulkanDevice::createDescriptorSetLayout(const ASH::DescriptorSetLayoutDesc& desc)
{
    return std::make_unique<VulkanDescriptorSetLayout>(m_device, desc);
}

std::unique_ptr<ASH::DescriptorSet> VulkanDevice::createDescriptorSet(ASH::DescriptorSetLayout* layout)
{
    auto* vulkanLayout = dynamic_cast<VulkanDescriptorSetLayout*>(layout);
    return std::make_unique<VulkanDescriptorSet>(m_device, m_descriptorPool, vulkanLayout->getHandle());
}

std::unique_ptr<ASH::CommandBuffer> VulkanDevice::createCommandBuffer()
{
    VkCommandPool pool = getOrCreateCommandPool();
    return std::make_unique<VulkanCommandBuffer>(m_device, pool);
}

std::unique_ptr<ASH::Semaphore> VulkanDevice::createSemaphore()
{
    return std::make_unique<VulkanSemaphore>(m_device);
}

std::unique_ptr<ASH::Fence> VulkanDevice::createFence(bool initiallySignaled)
{
    return std::make_unique<VulkanFence>(m_device, initiallySignaled);
}

}