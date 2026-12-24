// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

// The part of OpenGL 4.1 the stage uses, declared and loaded here: Windows has no header past OpenGL 1.1, and nothing
// has to be installed to build. The names are OpenGL's (glClear...), in pf::stage.
#if defined(_WIN32)
#define PF_GLAPI __stdcall
#else
#define PF_GLAPI
#endif

namespace pf::stage {

using GLenum = unsigned int; using GLbitfield = unsigned int; using GLuint = unsigned int; using GLint = int;
using GLsizei = int; using GLboolean = unsigned char; using GLubyte = unsigned char; using GLfloat = float;
using GLchar = char; using GLsizeiptr = std::ptrdiff_t; using GLintptr = std::ptrdiff_t; using GLuint64 = std::uint64_t;
using GLsync = struct __GLsync*;

inline constexpr GLuint64 GL_TIMEOUT_IGNORED = ~(GLuint64) 0;
inline constexpr GLenum
    GL_TRIANGLES = 0x4,
    GL_TRIANGLE_STRIP = 0x5,
    GL_DEPTH_BUFFER_BIT = 0x100,
    GL_COLOR_BUFFER_BIT = 0x4000,
    GL_ZERO = 0x0,
    GL_ONE = 0x1,
    GL_SRC_ALPHA = 0x302,
    GL_ONE_MINUS_SRC_ALPHA = 0x303,
    GL_FRONT = 0x404,
    GL_BACK = 0x405,
    GL_CW = 0x900,
    GL_CCW = 0x901,
    GL_CULL_FACE = 0xB44,
    GL_SCISSOR_TEST = 0xC11,
    GL_DEPTH_TEST = 0xB71,
    GL_BLEND = 0xBE2,
    GL_TEXTURE_2D = 0xDE1,
    GL_EXTENSIONS = 0x1F03,
    GL_NUM_EXTENSIONS = 0x821D,
    GL_COMPLETION_STATUS_KHR = 0x91B1, // GL_KHR_parallel_shader_compile, asked for before it is used
    GL_UNSIGNED_BYTE = 0x1401,
    GL_UNSIGNED_INT_8_8_8_8_REV = 0x8367,
    GL_UNSIGNED_SHORT = 0x1403,
    GL_FLOAT = 0x1406,
    GL_RED = 0x1903,
    GL_RGB = 0x1907,
    GL_RGBA = 0x1908,
    GL_BGRA = 0x80E1,
    GL_VENDOR = 0x1F00,
    GL_RENDERER = 0x1F01,
    GL_VERSION = 0x1F02,
    GL_NEAREST = 0x2600,
    GL_LINEAR = 0x2601,
    GL_LINEAR_MIPMAP_LINEAR = 0x2703,
    GL_LINEAR_MIPMAP_NEAREST = 0x2701,
    GL_TEXTURE_MAG_FILTER = 0x2800,
    GL_TEXTURE_MIN_FILTER = 0x2801,
    GL_TEXTURE_WRAP_S = 0x2802,
    GL_TEXTURE_WRAP_T = 0x2803,
    GL_CLAMP_TO_EDGE = 0x812F,
    GL_CLAMP_TO_BORDER = 0x812D,
    GL_TEXTURE_MAX_LEVEL = 0x813D,
    GL_TEXTURE0 = 0x84C0,
    GL_BYTE = 0x1400,
    GL_SHORT = 0x1402,
    GL_LESS = 0x0201,
    GL_LEQUAL = 0x0203,
    GL_MULTISAMPLE = 0x809D,
    GL_SAMPLE_SHADING = 0x8C36,
    GL_MAX_COLOR_TEXTURE_SAMPLES = 0x910E,
    GL_MAX_SAMPLES = 0x8D57,
    GL_TEXTURE_3D = 0x806F,
    GL_TEXTURE_WRAP_R = 0x8072,
    GL_REPEAT = 0x2901,
    GL_RGBA8 = 0x8058,
    GL_RGBA16F = 0x881A,
    GL_RGBA32F = 0x8814,
    GL_R11F_G11F_B10F = 0x8C3A,
    GL_DEPTH_COMPONENT24 = 0x81A6,
    GL_ARRAY_BUFFER = 0x8892,
    GL_ELEMENT_ARRAY_BUFFER = 0x8893,
    GL_PIXEL_PACK_BUFFER = 0x88EB,
    GL_UNIFORM_BUFFER = 0x8A11,
    GL_STREAM_DRAW = 0x88E0,
    GL_STREAM_READ = 0x88E1,
    GL_STATIC_DRAW = 0x88E4,
    GL_DYNAMIC_DRAW = 0x88E8,
    GL_FRAGMENT_SHADER = 0x8B30,
    GL_VERTEX_SHADER = 0x8B31,
    GL_COMPILE_STATUS = 0x8B81,
    GL_LINK_STATUS = 0x8B82,
    GL_TEXTURE_2D_MULTISAMPLE = 0x9100,
    GL_FRAMEBUFFER = 0x8D40,
    GL_READ_FRAMEBUFFER = 0x8CA8,
    GL_DRAW_FRAMEBUFFER = 0x8CA9,
    GL_RENDERBUFFER = 0x8D41,
    GL_COLOR_ATTACHMENT0 = 0x8CE0,
    GL_DEPTH_ATTACHMENT = 0x8D00,
    GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
    GL_MAP_READ_BIT = 0x1,
    GL_TIME_ELAPSED = 0x88BF,
    GL_TIMESTAMP = 0x8E28,
    GL_SRGB8 = 0x8C41,
    GL_SRGB8_ALPHA8 = 0x8C43,
    GL_QUERY_RESULT = 0x8866,
    GL_SYNC_GPU_COMMANDS_COMPLETE = 0x9117,
    GL_SYNC_FLUSH_COMMANDS_BIT = 0x1,
    GL_TIMEOUT_EXPIRED = 0x911B,
    GL_PACK_ALIGNMENT = 0xD05,
    GL_UNPACK_ALIGNMENT = 0xCF5;

extern void (PF_GLAPI* glActiveTexture)(GLenum);
extern void (PF_GLAPI* glAttachShader)(GLuint, GLuint);
extern void (PF_GLAPI* glBeginQuery)(GLenum, GLuint);
extern void (PF_GLAPI* glBindAttribLocation)(GLuint, GLuint, const GLchar*);
extern void (PF_GLAPI* glBindBuffer)(GLenum, GLuint);
extern void (PF_GLAPI* glBindBufferBase)(GLenum, GLuint, GLuint);
extern void (PF_GLAPI* glBindFragDataLocation)(GLuint, GLuint, const GLchar*);
extern void (PF_GLAPI* glBindFramebuffer)(GLenum, GLuint);
extern void (PF_GLAPI* glBindRenderbuffer)(GLenum, GLuint);
extern void (PF_GLAPI* glBindTexture)(GLenum, GLuint);
extern void (PF_GLAPI* glBindVertexArray)(GLuint);
extern void (PF_GLAPI* glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
extern void (PF_GLAPI* glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
extern void (PF_GLAPI* glBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
extern void (PF_GLAPI* glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void*);
extern GLenum (PF_GLAPI* glCheckFramebufferStatus)(GLenum);
extern void (PF_GLAPI* glClear)(GLbitfield);
extern void (PF_GLAPI* glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
extern GLenum (PF_GLAPI* glClientWaitSync)(GLsync, GLbitfield, GLuint64);
extern void (PF_GLAPI* glColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
extern void (PF_GLAPI* glCompileShader)(GLuint);
extern GLuint (PF_GLAPI* glCreateProgram)();
extern GLuint (PF_GLAPI* glCreateShader)(GLenum);
extern void (PF_GLAPI* glCullFace)(GLenum);
extern void (PF_GLAPI* glDeleteBuffers)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDeleteFramebuffers)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDeleteProgram)(GLuint);
extern void (PF_GLAPI* glDeleteQueries)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDeleteRenderbuffers)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDeleteShader)(GLuint);
extern void (PF_GLAPI* glDeleteSync)(GLsync);
extern void (PF_GLAPI* glDeleteTextures)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDeleteVertexArrays)(GLsizei, const GLuint*);
extern void (PF_GLAPI* glDepthFunc)(GLenum);
extern void (PF_GLAPI* glDepthMask)(GLboolean);
extern void (PF_GLAPI* glDisable)(GLenum);
extern void (PF_GLAPI* glDrawArrays)(GLenum, GLint, GLsizei);
extern void (PF_GLAPI* glDrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);
extern void (PF_GLAPI* glDrawBuffers)(GLsizei, const GLenum*);
extern void (PF_GLAPI* glDrawElementsInstanced)(GLenum, GLsizei, GLenum, const void*, GLsizei);
extern void (PF_GLAPI* glEnable)(GLenum);
extern void (PF_GLAPI* glEnableVertexAttribArray)(GLuint);
extern void (PF_GLAPI* glEndQuery)(GLenum);
extern void (PF_GLAPI* glQueryCounter)(GLuint, GLenum);
extern GLsync (PF_GLAPI* glFenceSync)(GLenum, GLbitfield);
extern void (PF_GLAPI* glFinish)();
extern void (PF_GLAPI* glFlush)();
extern void (PF_GLAPI* glFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
extern void (PF_GLAPI* glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
extern void (PF_GLAPI* glFrontFace)(GLenum);
extern void (PF_GLAPI* glGenBuffers)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenFramebuffers)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenQueries)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenRenderbuffers)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenTextures)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenVertexArrays)(GLsizei, GLuint*);
extern void (PF_GLAPI* glGenerateMipmap)(GLenum);
extern GLenum (PF_GLAPI* glGetError)();
extern void (PF_GLAPI* glGetIntegerv)(GLenum, GLint*);
extern void (PF_GLAPI* glGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void (PF_GLAPI* glGetAttachedShaders)(GLuint, GLsizei, GLsizei*, GLuint*);
extern const GLubyte* (PF_GLAPI* glGetStringi)(GLenum, GLuint);
extern void (PF_GLAPI* glMaxShaderCompilerThreadsKHR)(GLuint); // (null where the driver has it not; the one here that may be)
extern void (PF_GLAPI* glGetProgramiv)(GLuint, GLenum, GLint*);
extern void (PF_GLAPI* glGetQueryObjectui64v)(GLuint, GLenum, GLuint64*);
extern void (PF_GLAPI* glGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void (PF_GLAPI* glGetShaderiv)(GLuint, GLenum, GLint*);
extern const GLubyte* (PF_GLAPI* glGetString)(GLenum);
extern GLuint (PF_GLAPI* glGetUniformBlockIndex)(GLuint, const GLchar*);
extern GLint (PF_GLAPI* glGetUniformLocation)(GLuint, const GLchar*);
extern void (PF_GLAPI* glLinkProgram)(GLuint);
extern void* (PF_GLAPI* glMapBufferRange)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
extern void (PF_GLAPI* glMinSampleShading)(GLfloat);
extern void (PF_GLAPI* glPixelStorei)(GLenum, GLint);
extern void (PF_GLAPI* glReadBuffer)(GLenum);
extern void (PF_GLAPI* glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
extern void (PF_GLAPI* glRenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
extern void (PF_GLAPI* glScissor)(GLint, GLint, GLsizei, GLsizei);
extern void (PF_GLAPI* glShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
extern void (PF_GLAPI* glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
extern void (PF_GLAPI* glTexImage2DMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean);
extern void (PF_GLAPI* glTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
extern void (PF_GLAPI* glTexImage3D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
extern void (PF_GLAPI* glTexParameteri)(GLenum, GLenum, GLint);
extern void (PF_GLAPI* glTexParameterf)(GLenum, GLenum, GLfloat);
extern void (PF_GLAPI* glUniform1f)(GLint, GLfloat);
extern void (PF_GLAPI* glUniform1i)(GLint, GLint);
extern void (PF_GLAPI* glUniform2f)(GLint, GLfloat, GLfloat);
extern void (PF_GLAPI* glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
extern void (PF_GLAPI* glUniformBlockBinding)(GLuint, GLuint, GLuint);
extern GLboolean (PF_GLAPI* glUnmapBuffer)(GLenum);
extern void (PF_GLAPI* glUseProgram)(GLuint);
extern void (PF_GLAPI* glVertexAttribDivisor)(GLuint, GLuint);
extern void (PF_GLAPI* glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
extern void (PF_GLAPI* glViewport)(GLint, GLint, GLsizei, GLsizei);

/// Loads them all through `get` (the context's own way to find a function), the context being current. False when one
/// is missing.
bool loadGL(void* (*get)(const char* name));

} // namespace pf::stage
