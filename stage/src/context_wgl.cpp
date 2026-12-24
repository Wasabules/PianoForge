// SPDX-License-Identifier: AGPL-3.0-or-later

// Windows: a context on a window never shown. The card is the system's choice for this program; on a laptop with two,
// the exports below ask NVIDIA's and AMD's drivers for the strong one.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far

#include "context.hpp"

#include <type_traits>

extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

// (windows.h brings no OpenGL here: its few functions of opengl32.dll are declared as they are.)
#pragma warning(push)
#pragma warning(disable : 4005)
#include "gl.hpp"
#pragma warning(pop)

namespace pf::stage {

namespace {

void* find(const char* name)
{
    if (auto* f = reinterpret_cast<void*>(wglGetProcAddress(name)); f != nullptr && f != (void*) 1 && f != (void*) 2 && f != (void*) 3 && f != (void*) -1)
        return f;
    static const HMODULE library = LoadLibraryW(L"opengl32.dll"); // OpenGL 1.1's own are not extensions
    return library != nullptr ? reinterpret_cast<void*>(GetProcAddress(library, name)) : nullptr;
}

class WglContext final : public Context {
public:
    ~WglContext() override
    {
        wglMakeCurrent(nullptr, nullptr);
        if (context != nullptr)
            wglDeleteContext(context);
        if (dc != nullptr)
            ReleaseDC(window, dc);
        if (window != nullptr)
            DestroyWindow(window);
    }

    bool open(std::string& error)
    {
        window = CreateWindowExW(0, L"STATIC", L"PianoForge Stage", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        dc = window != nullptr ? GetDC(window) : nullptr;
        PIXELFORMATDESCRIPTOR format {};
        format.nSize = sizeof format;
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.iPixelType = PFD_TYPE_RGBA;
        format.cColorBits = 32;
        const int chosen = dc != nullptr ? ChoosePixelFormat(dc, &format) : 0;
        HGLRC old = chosen != 0 && SetPixelFormat(dc, chosen, &format) ? wglCreateContext(dc) : nullptr;
        if (old == nullptr || !wglMakeCurrent(dc, old)) {
            error = "Windows gives no OpenGL context";
            return false;
        }
        using Create = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
        const auto create = reinterpret_cast<Create>(find("wglCreateContextAttribsARB"));
        const int wanted[] = { 0x2091, 4, 0x2092, 1, 0x9126, 1, 0 }; // version 4.1, the core profile
        context = create != nullptr ? create(dc, nullptr, wanted) : nullptr;
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(old);
        if (context == nullptr || !wglMakeCurrent(dc, context) || !loadGL(find)) {
            error = "the graphics card's driver has no OpenGL 4.1";
            return false;
        }
        return true;
    }

private:
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
};

} // namespace

std::vector<std::string> Context::cards()
{
    std::string error;
    const auto c = make({}, error);
    return c != nullptr ? std::vector<std::string> { reinterpret_cast<const char*>(glGetString(GL_RENDERER)) } : std::vector<std::string> {};
}

std::unique_ptr<Context> Context::make(const std::string&, std::string& error)
{
    auto c = std::make_unique<WglContext>();
    if (!c->open(error))
        return nullptr;
    return c;
}

} // namespace pf::stage
