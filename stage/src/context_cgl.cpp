// SPDX-License-Identifier: AGPL-3.0-or-later

// macOS: a CGL context without a window (OpenGL 4.1, deprecated there but still served, over Metal).
#include "context.hpp"
#include "gl.hpp"

#include <cstdlib>
#include <dlfcn.h>

// CGL's few declarations, without the system's OpenGL headers (their names are gl.hpp's).
extern "C" {
typedef struct _CGLContextObject* CGLContextObj;
typedef struct _CGLPixelFormatObject* CGLPixelFormatObj;
int CGLChoosePixelFormat(const int* attributes, CGLPixelFormatObj* format, int* count);
int CGLDestroyPixelFormat(CGLPixelFormatObj format);
int CGLCreateContext(CGLPixelFormatObj format, CGLContextObj share, CGLContextObj* context);
int CGLDestroyContext(CGLContextObj context);
int CGLSetCurrentContext(CGLContextObj context);
}

namespace pf::stage {

namespace {

void* find(const char* name)
{
    static void* const library = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
    return library != nullptr ? dlsym(library, name) : nullptr;
}

class CglContext final : public Context {
public:
    ~CglContext() override
    {
        CGLSetCurrentContext(nullptr);
        if (context != nullptr)
            CGLDestroyContext(context);
    }

    bool open()
    {
        // The profile, OpenGL 4 core; accelerated, unless Apple's own renderer will do, on the processor: a virtual machine has no other (the
        // CI's), but it is far too slow to be shown, so only when it is asked for.
        const bool slowly = std::getenv("PIANOFORGE_STAGE_SOFTWARE") != nullptr;
        const int wanted[] = { 99, 0x4100, slowly ? 0 : 73, 0 };
        CGLPixelFormatObj format = nullptr;
        int count = 0;
        if (CGLChoosePixelFormat(wanted, &format, &count) != 0 || format == nullptr)
            return false;
        const bool made = CGLCreateContext(format, nullptr, &context) == 0 && CGLSetCurrentContext(context) == 0;
        CGLDestroyPixelFormat(format);
        return made && loadGL(find);
    }

private:
    CGLContextObj context = nullptr;
};

} // namespace

std::vector<std::string> Context::cards()
{
    CglContext c;
    return c.open() ? std::vector<std::string> { reinterpret_cast<const char*>(glGetString(GL_RENDERER)) } : std::vector<std::string> {};
}

std::unique_ptr<Context> Context::make(const std::string&, std::string& error)
{
    auto c = std::make_unique<CglContext>();
    if (c->open())
        return c;
    error = "macOS gives no OpenGL 4.1 context";
    return nullptr;
}

} // namespace pf::stage
