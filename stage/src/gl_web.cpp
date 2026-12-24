// SPDX-License-Identifier: AGPL-3.0-or-later

// OpenGL as a browser has it (WebGL 2, about OpenGL ES 3.0), given to the renderer as the rest of the systems give theirs: by name.
// What it has not is little, and answered here: the card's clocks (a page measures itself), the shading of each point of a pixel,
// and pictures of several points a pixel that a shader reads (Renderer::resize draws into a buffer instead). An error that the
// browser would write in its console at each picture is not worth the asking.
#include "gl.hpp"

#include <emscripten/html5_webgl.h>

#include <cstring>

namespace pf::stage {

namespace {

void nothingQuery(GLenum, GLuint) {}
void nothingEnd(GLenum) {}
void nothingCounter(GLuint, GLenum) {}
void noTime(GLuint, GLenum, GLuint64* out) { *out = 0; }
void nothingShading(GLfloat) {}
void nothingFragData(GLuint, GLuint, const GLchar*) {}
void noMultisample(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean) {}
void* noMap(GLenum, GLintptr, GLsizeiptr, GLbitfield) { return nullptr; }
GLboolean noUnmap(GLenum) { return 0; }
void nothingThreads(GLuint) {} // (the browser compiles aside by itself, where it says it can)

void (*enableReal)(GLenum) = nullptr;
void (*disableReal)(GLenum) = nullptr;
void (*integerReal)(GLenum, GLint*) = nullptr;
void enable(GLenum what) { if (what != GL_SAMPLE_SHADING) enableReal(what); }
void disable(GLenum what) { if (what != GL_SAMPLE_SHADING) disableReal(what); }
void integer(GLenum what, GLint* out) { integerReal(what == GL_MAX_COLOR_TEXTURE_SAMPLES ? GL_MAX_SAMPLES : what, out); }

template <typename F>
void* as(F* f) { return reinterpret_cast<void*>(f); }

} // namespace

void* webGL(const char* name)
{
    const auto is = [name](const char* other) { return std::strcmp(name, other) == 0; };
    const auto real = [](const char* n) { return emscripten_webgl_get_proc_address(n); };
    if (is("glBeginQuery")) return as(nothingQuery);
    if (is("glEndQuery")) return as(nothingEnd);
    if (is("glQueryCounter")) return as(nothingCounter);
    if (is("glGetQueryObjectui64v")) return as(noTime);
    if (is("glMinSampleShading")) return as(nothingShading);
    if (is("glBindFragDataLocation")) return as(nothingFragData);
    if (is("glTexImage2DMultisample")) return as(noMultisample);
    if (is("glMapBufferRange")) return as(noMap);
    if (is("glUnmapBuffer")) return as(noUnmap);
    if (is("glMaxShaderCompilerThreadsKHR")) return as(nothingThreads);
    if (is("glEnable")) { enableReal = reinterpret_cast<void (*)(GLenum)>(real(name)); return as(enable); }
    if (is("glDisable")) { disableReal = reinterpret_cast<void (*)(GLenum)>(real(name)); return as(disable); }
    if (is("glGetIntegerv")) { integerReal = reinterpret_cast<void (*)(GLenum, GLint*)>(real(name)); return as(integer); }
    return real(name);
}

} // namespace pf::stage
