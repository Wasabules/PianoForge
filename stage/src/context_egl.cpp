// SPDX-License-Identifier: AGPL-3.0-or-later

// Linux: EGL on a graphics card itself (EGL_EXT_platform_device), so no display server is involved: a card the desktop
// does not run on, a machine without a desktop. libEGL is loaded at run time.
#include "context.hpp"
#include "gl.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace pf::stage {

namespace {

using EGLDisplay = void*; using EGLConfig = void*; using EGLContext = void*; using EGLSurface = void*; using EGLDevice = void*;
constexpr int kNone = 0x3038, kPbufferBit = 1, kSurfaceType = 0x3033, kRenderableType = 0x3040, kOpenGLBit = 8, kOpenGLApi = 0x30A2,
              kPlatformDevice = 0x313F, kMajor = 0x3098, kMinor = 0x30FB, kProfile = 0x30FD, kCoreBit = 1;

struct Egl {
    void* (*getProcAddress)(const char*) = nullptr;
    EGLDisplay (*getPlatformDisplay)(unsigned, void*, const int*) = nullptr;
    unsigned (*queryDevices)(int, EGLDevice*, int*) = nullptr;
    unsigned (*initialize)(EGLDisplay, int*, int*) = nullptr;
    unsigned (*terminate)(EGLDisplay) = nullptr;
    unsigned (*bindApi)(unsigned) = nullptr;
    unsigned (*chooseConfig)(EGLDisplay, const int*, EGLConfig*, int, int*) = nullptr;
    EGLContext (*createContext)(EGLDisplay, EGLConfig, EGLContext, const int*) = nullptr;
    unsigned (*destroyContext)(EGLDisplay, EGLContext) = nullptr;
    unsigned (*makeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext) = nullptr;
    bool ok = false;

    Egl()
    {
        void* lib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (lib == nullptr)
            return;
        ok = true;
        const auto load = [&](auto& f, const char* name, bool extension = false) {
            void* p = extension && getProcAddress != nullptr ? getProcAddress(name) : dlsym(lib, name);
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(p);
            ok = ok && f != nullptr;
        };
        load(getProcAddress, "eglGetProcAddress");
        load(getPlatformDisplay, "eglGetPlatformDisplayEXT", true);
        load(queryDevices, "eglQueryDevicesEXT", true);
        load(initialize, "eglInitialize");
        load(terminate, "eglTerminate");
        load(bindApi, "eglBindAPI");
        load(chooseConfig, "eglChooseConfig");
        load(createContext, "eglCreateContext");
        load(destroyContext, "eglDestroyContext");
        load(makeCurrent, "eglMakeCurrent");
    }
};

Egl& egl()
{
    static Egl e;
    return e;
}

void* find(const char* name) { return egl().getProcAddress(name); }

class EglContext final : public Context {
public:
    ~EglContext() override
    {
        egl().makeCurrent(display, nullptr, nullptr, nullptr);
        if (context != nullptr)
            egl().destroyContext(display, context);
    }

    bool open(EGLDevice device)
    {
        Egl& e = egl();
        display = e.getPlatformDisplay(kPlatformDevice, device, nullptr);
        int major = 0, minor = 0, count = 0;
        if (display == nullptr || !e.initialize(display, &major, &minor))
            return false;
        const int wanted[] = { kSurfaceType, kPbufferBit, kRenderableType, kOpenGLBit, kNone };
        EGLConfig config = nullptr;
        if (!e.bindApi(kOpenGLApi) || !e.chooseConfig(display, wanted, &config, 1, &count) || count < 1)
            return false;
        const int version[] = { kMajor, 4, kMinor, 1, kProfile, kCoreBit, kNone };
        context = e.createContext(display, config, nullptr, version);
        if (context == nullptr || !e.makeCurrent(display, nullptr, nullptr, context) || !loadGL(find))
            return false;
        name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        return true;
    }

    std::string name;

private:
    EGLDisplay display = nullptr;
    EGLContext context = nullptr;
};

std::vector<EGLDevice> devices()
{
    EGLDevice list[16] {};
    int n = 0;
    if (!egl().ok || !egl().queryDevices(16, list, &n))
        return {};
    return std::vector<EGLDevice>(list, list + n);
}

/// Every device that gives a context, with its name, the best guess first (Mesa lists a card it cannot drive too).
std::vector<std::pair<EGLDevice, std::string>> usable()
{
    std::vector<std::pair<EGLDevice, std::string>> found;
    for (EGLDevice d : devices()) {
        EglContext c;
        if (c.open(d))
            found.emplace_back(d, c.name);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return cardRank(a.second) > cardRank(b.second); });
    return found;
}

} // namespace

std::vector<std::string> Context::cards()
{
    std::vector<std::string> names;
    for (const auto& [device, name] : usable())
        names.push_back(name);
    return names;
}

std::unique_ptr<Context> Context::make(const std::string& card, std::string& error)
{
    if (!egl().ok) {
        error = "libEGL is not there, or too old";
        return nullptr;
    }
    for (const auto& [device, name] : usable()) {
        if (!cardNamed(name, card))
            continue;
        auto c = std::make_unique<EglContext>();
        if (c->open(device))
            return c;
    }
    error = card.empty() ? "no graphics card gives an OpenGL 4.1 context" : "no graphics card named like \"" + card + "\" gives an OpenGL 4.1 context";
    return nullptr;
}

} // namespace pf::stage
