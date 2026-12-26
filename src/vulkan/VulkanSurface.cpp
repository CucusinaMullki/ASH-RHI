#include "ASH/Types.h"
#include "VulkanDevice.h"
#include "VulkanResult.h"

namespace ASH::vulkan
{
std::vector<const char*> VulkanDevice::getRequiredSurfaceExtensions(const ASH::SurfaceDesc &desc)
{
    if (std::holds_alternative<std::monostate>(desc))
        return {};

#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (std::holds_alternative<ASH::Win32SurfaceDesc>(desc))
        return { VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
#endif

#ifdef VK_USE_PLATFORM_XLIB_KHR
    if (std::holds_alternative<ASH::XlibSurfaceDesc>(desc))
        return { VK_KHR_XLIB_SURFACE_EXTENSION_NAME };
#endif

#ifdef VK_USE_PLATFORM_WAYLAND_KHR
    if (std::holds_alternative<ASH::WaylandSurfaceDesc>(desc))
        return { VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME };
#endif

    throw std::runtime_error("Unsupported surface extension");
}

void VulkanDevice::createSurface(const ASH::SurfaceDesc& desc)
{
    if (std::holds_alternative<std::monostate>(desc))
        return;

#ifdef VK_USE_PLATFORM_WIN32_KHR

    if (const auto* win32 = std::get_if<ASH::Win32SurfaceDesc>(&desc))
    {
        VkWin32SurfaceCreateInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        info.hwnd = static_cast<HWND>(win32->hwnd);
        info.hinstance = static_cast<HINSTANCE>(win32->hinstance);

        VK_CHECK(vkCreateWin32SurfaceKHR(m_instance, &info, nullptr, &m_surface), "vkCreateWin32SurfaceKHR");

        return;
    }
#endif

#ifdef VK_USE_PLATFORM_XLIB_KHR
    if (const auto* xlib = std::get_if<ASH::XlibSurfaceDesc>(&desc))
    {
        VkXlibSurfaceCreateInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
        info.dpy = static_cast<Display*>(xlib->display);
        info.window = static_cast<Window>(xlib->window);

        auto create = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(vkGetInstanceProcAddr(m_instance, "vkCreateXlibSurfaceKHR"));

        if (!create)
            throw std::runtime_error("Xlib surface extension unavailable");

        VK_CHECK(create(m_instance, &info, nullptr, &m_surface), "vkCreateXlibSurfaceKHR");
        return;
    }
#endif

#ifdef VK_USE_PLATFORM_WAYLAND_KHR
    if (const auto* wayland = std::get_if<ASH::WaylandSurfaceDesc>(&desc))
    {
        VkWaylandSurfaceCreateInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
        info.display = static_cast<wl_display*>(wayland->display);
        info.surface = static_cast<wl_surface*>(wayland->surface);

        auto create = reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(vkGetInstanceProcAddr(m_instance, "vkCreateWaylandSurfaceKHR"));

        if (!create)
            throw std::runtime_error("Wayland surface extension unavailable");
    }
#endif

    throw std::runtime_error("Unsupported window system");
}
}
