#pragma once
#include <variant>

namespace ASH
{
    struct Win32SurfaceDesc
    {
        void* hwnd = nullptr;
        void* hinstance = nullptr;
    };

    struct XlibSurfaceDesc
    {
        void* display = nullptr;
    };

    struct WaylandSurfaceDesc
    {
        void* display = nullptr;
        void* surface = nullptr;
    };

    using SurfaceDesc = std::variant<
        std::monostate,
        Win32SurfaceDesc,
        XlibSurfaceDesc,
        WaylandSurfaceDesc
    >;
}