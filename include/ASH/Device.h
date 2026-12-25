#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace ASH
{

struct BufferDesc;
struct TextureDesc;
struct RenderPassDesc;
struct FramebufferDesc;
struct GraphicsPipelineDesc;
struct ComputePipelineDesc;
struct SwapChainDesc;

class Semaphore;
class Fence;

class Buffer;
class Texture;
class RenderPass;
class Framebuffer;
class Pipeline;
class SwapChain;
class CommandBuffer;

struct DescriptorSetLayoutDesc;
struct SamplerDesc;

class DescriptorSetLayout;
class DescriptorSet;
class Sampler;

enum class PipelineStage : uint8_t 
{
    ColorAttachmentOutput,
    Transfer,
    AllCommands,
};
enum class Backend
{
    Vulkan,
};

struct SubmitInfo
{
    CommandBuffer* commandBuffer = nullptr;
    Semaphore* waitSemaphore = nullptr;
    PipelineStage waitStage = PipelineStage::AllCommands;
    Semaphore* signalSemaphore = nullptr;
    Fence* signalFence = nullptr;
};

struct NativeDeviceHandles
{
    void* physicalDevice = nullptr;
    void* device = nullptr;
    void* graphicsQueue = nullptr;
    uint32_t graphicsFamily = 0;
};

class Device
{
public:
    virtual ~Device() = default;

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    virtual std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc) = 0;
    virtual std::unique_ptr<Texture> createTexture(const TextureDesc& desc) = 0;
    virtual std::unique_ptr<RenderPass> createRenderPass(const RenderPassDesc& desc) = 0;
    virtual std::unique_ptr<Framebuffer> createFramebuffer(const FramebufferDesc& desc) = 0;
    virtual std::unique_ptr<Pipeline> createGraphicsPipeline(const GraphicsPipelineDesc& desc) = 0;
    virtual std::unique_ptr<Pipeline> createComputePipeline(const ComputePipelineDesc& desc) = 0;
    virtual std::unique_ptr<SwapChain> createSwapChain(const SwapChainDesc& desc) =0 ;
    virtual std::unique_ptr<CommandBuffer> createCommandBuffer() = 0;
    virtual std::unique_ptr<DescriptorSetLayout> createDescriptorSetLayout(const DescriptorSetLayoutDesc& desc) = 0;
    virtual std::unique_ptr<DescriptorSet> createDescriptorSet(DescriptorSetLayout* layout) = 0;
    virtual std::unique_ptr<Sampler> createSampler(const SamplerDesc& desc) = 0;
    virtual std::unique_ptr<Semaphore> createSemaphore() = 0;
    virtual std::unique_ptr<Fence> createFence(bool initiallySignaled) = 0;

    [[nodiscard]] virtual bool isRayTracingSupported() const { return false; }
    [[nodiscard]] virtual NativeDeviceHandles getNativeHandles() const { return {}; }

    virtual void attachSurface(void* nativeSurfaceHandle) = 0;
    virtual void submit(const SubmitInfo& info) = 0;
    virtual void waitIdle() = 0;

protected:
    Device() = default;
};

std::unique_ptr<Device> createDevice(Backend backend, bool enableValidation, const std::vector<const char*>& requiredExtensions = {});

}