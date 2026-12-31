// SPDX-License-Identifier: AGPL-3.0-or-later

#include "flat.hpp"

#include "stage_shaders.hpp"

#include <cstring>
#include <string_view>

namespace pf::stage {

namespace {

using pfobs::Param;
using pfobs::Shape;

// A rectangle of the picture, in its pixels, y down; the first row of the image is the top one.
constexpr const char* kQuad = R"glsl(#version 410 core
uniform vec4 pf_place; // x, y, width, height
uniform vec2 pf_whole;
out vec2 pf_uv;
void main()
{
    pf_uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = vec4((pf_place.xy + pf_uv * pf_place.zw) / pf_whole * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

constexpr const char* kSparks = R"glsl(#version 410 core
layout(location = 0) in vec4 at; // where, how far across it
layout(location = 1) in vec4 tint;
layout(location = 2) in vec2 life;
uniform vec2 pf_whole;
out vec2 pf_uv;
out vec4 pf_tint;
flat out vec2 pf_life;
void main()
{
    pf_uv = at.zw;
    pf_tint = tint;
    pf_life = life;
    gl_Position = vec4(at.xy / pf_whole * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

/// The ground when nothing is behind: dark, a little less so toward the keys, without steps.
constexpr const char* kGround = R"glsl(#version 410 core
in vec2 pf_uv;
out vec4 pf_out;
void main()
{
    float grain = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    pf_out = vec4(mix(vec3(0.030, 0.034, 0.042), vec3(0.074, 0.084, 0.102), pf_uv.y * pf_uv.y) + grain / 255.0, 1.0);
}
)glsl";

void replaceAll(std::string& s, std::string_view what, std::string_view by)
{
    for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + by.size()))
        s.replace(at, what.size(), by);
}

/// Without the blocks that begin a line with `what`, each to its closing brace.
void without(std::string& s, const std::string& what)
{
    for (std::size_t at = s.find("\n" + what); at != std::string::npos; at = s.find("\n" + what, at)) {
        std::size_t i = s.find('{', at);
        for (int deep = 0; i < s.size(); ++i) {
            deep += s[i] == '{' ? 1 : s[i] == '}' ? -1 : 0;
            if (deep == 0)
                break;
        }
        i = std::min(s.size(), i + 1);
        s.erase(at + 1, (i < s.size() && s[i] == ';' ? i + 1 : i) - at - 1);
    }
}

/// OBS's shader (HLSL's words, those that OBS takes) in OpenGL's, `pixelShader` being the one that is drawn with.
std::string inGlsl(const char* pixelShader)
{
    static const std::string common = [] {
        std::string s = std::string("\n") + shaders::pianoforge_keyboard;
        for (const char* block : { "sampler_state ", "struct VertData", "VertData VSDefault", "struct SparkData", "SparkData VSSpark", "technique " })
            without(s, block);
        replaceAll(s, "uniform float4x4 ViewProj;", "");
        replaceAll(s, "uniform texture2d ", "uniform sampler2D ");
        replaceAll(s, "image.Sample(linearClamp, ", "texture(image, ");
        replaceAll(s, "line_points.Load(int3(", "texelFetch(line_points, ivec2(");
        replaceAll(s, ", 0, 0))", ", 0), 0)");
        replaceAll(s, " : TARGET", "");
        return R"glsl(#version 410 core
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define saturate(x) clamp(x, 0.0, 1.0)
struct VertData { vec2 uv; };
struct SparkData { vec4 color; vec2 uv; vec4 spark; };
)glsl" + s;
    }();
    const bool sparks = std::strcmp(pixelShader, "PSSpark") == 0;
    return common + "\nin vec2 pf_uv;\nout vec4 pf_out;\n"
        + (sparks ? "in vec4 pf_tint;\nflat in vec2 pf_life;\nvoid main()\n{\n    pf_out = PSSpark(SparkData(pf_tint, pf_uv, vec4(pf_life, 0.0, 0.0)));\n}\n"
                  : std::string("void main()\n{\n    pf_out = ") + pixelShader + "(VertData(pf_uv));\n}\n");
}

} // namespace

/// The picture's canvas (keyboard_picture.hpp), on `board`.
class FlatDrawing::Paper final : public pfobs::Canvas {
public:
    explicit Paper(FlatDrawing& drawing) : d(drawing) {}

    void over() override { glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    void add() override { glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    bool use(Shape shape) override
    {
        const Program& p = d.shapes[(std::size_t) shape];
        if (&p != current) {
            current = &p;
            glUseProgram(p.id);
            glUniform2f(p.whole, (float) d.w, (float) d.h);
        }
        return true;
    }
    void set(Param p, float value) override { glUniform1f(current->params[(std::size_t) p], value); }
    void set(Param p, float x, float y) override { glUniform2f(current->params[(std::size_t) p], x, y); }
    void color(Param p, std::uint32_t c, float alpha) override
    {
        const auto part = [c](int shift) { return (float) ((c >> shift) & 0xFFu) / 255.0f; };
        glUniform4f(current->params[(std::size_t) p], part(0), part(8), part(16), part(24) * alpha);
    }
    void points(const float* four) override
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, d.linePoints[d.nextLine]);
        d.nextLine = (d.nextLine + 1) % d.linePoints.size();
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pfobs::kLinePoints, 1, GL_RGBA, GL_FLOAT, four);
    }
    void quad(float x0, float y0, float x1, float y1) override
    {
        glBindVertexArray(d.empty);
        glUniform4f(current->place, x0, y0, x1 - x0, y1 - y0);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    void sparks(const pfobs::SparkCorner* corners, int count) override
    {
        glBindVertexArray(d.sparksVao);
        glBindBuffer(GL_ARRAY_BUFFER, d.sparksBuffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) ((std::size_t) count * sizeof *corners), corners, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, count);
    }
    void finish() override {}

private:
    FlatDrawing& d;
    const Program* current = nullptr;
};

GLuint FlatDrawing::link(const char* vertex, const std::string& fragment, std::string& error)
{
    const GLuint p = glCreateProgram();
    char log[8192] {};
    for (const auto& [kind, body] : { std::pair { GL_VERTEX_SHADER, vertex }, std::pair { GL_FRAGMENT_SHADER, fragment.c_str() } }) {
        const GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &body, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (ok == 0 && error.empty()) {
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            error = std::string("a shader of the flat keyboard does not compile: ") + log;
        }
        glAttachShader(p, s);
        glDeleteShader(s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok == 0 && error.empty()) {
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        error = std::string("the flat keyboard's shaders do not link: ") + log;
    }
    return p;
}

FlatDrawing::Program FlatDrawing::program(const char* pixelShader, std::string& error)
{
    Program p;
    p.id = pixelShader == nullptr ? link(kQuad, kGround, error) : link(std::strcmp(pixelShader, "PSSpark") == 0 ? kSparks : kQuad, inGlsl(pixelShader), error);
    p.place = glGetUniformLocation(p.id, "pf_place");
    p.whole = glGetUniformLocation(p.id, "pf_whole");
    for (std::size_t i = 0; i < p.params.size(); ++i)
        p.params[i] = glGetUniformLocation(p.id, pfobs::kParamNames[i]);
    return p; // (its one texture, if it has one, is the first: as uniforms are made)
}

bool FlatDrawing::start(std::string& error)
{
    constexpr const char* kPixelShaders[(int) Shape::count] = { "PSBox", "PSGlow", "PSBeam", "PSRing", "PSSpark", "PSLine", "PSAurora" };
    error.clear();
    for (std::size_t i = 0; i < shapes.size(); ++i)
        shapes[i] = program(kPixelShaders[i], error);
    image = program("PSImage", error);
    bright = program("PSBright", error);
    blur = program("PSBlur", error);
    bloom = program("PSBloom", error);
    ground = program(nullptr, error);
    if (!error.empty())
        return false;
    glGenVertexArrays(1, &empty);
    glGenVertexArrays(1, &sparksVao);
    glGenBuffers(1, &sparksBuffer);
    glBindVertexArray(sparksVao);
    glBindBuffer(GL_ARRAY_BUFFER, sparksBuffer);
    using Corner = pfobs::SparkCorner;
    const auto part = [](GLuint index, GLint count, GLenum kind, GLboolean whole, std::size_t from) {
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, count, kind, whole, (GLsizei) sizeof(Corner), reinterpret_cast<const void*>(from));
    };
    part(0, 4, GL_FLOAT, 0, offsetof(Corner, x));
    part(1, 4, GL_UNSIGNED_BYTE, 1, offsetof(Corner, color));
    part(2, 2, GL_FLOAT, 0, offsetof(Corner, brightness));
    glGenTextures((GLsizei) linePoints.size(), linePoints.data());
    for (const GLuint t : linePoints) {
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint) GL_RGBA32F, pfobs::kLinePoints, 1, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) GL_NEAREST);
    }
    return true;
}

FlatDrawing::~FlatDrawing()
{
    if (empty == 0)
        return;
    for (Target* t : { &board, &glowA, &glowB, &output })
        drop(*t);
    for (Pending& p : pending)
        if (p.buffer != 0) {
            if (p.fence != nullptr)
                glDeleteSync(p.fence);
            glDeleteBuffers(1, &p.buffer);
        }
    for (const Program& p : shapes)
        glDeleteProgram(p.id);
    for (const Program* p : { &image, &bright, &blur, &bloom, &ground })
        glDeleteProgram(p->id);
    glDeleteTextures((GLsizei) linePoints.size(), linePoints.data());
    glDeleteBuffers(1, &sparksBuffer);
    glDeleteVertexArrays(1, &sparksVao);
    glDeleteVertexArrays(1, &empty);
}

bool FlatDrawing::target(Target& t, int width, int height, std::string& error)
{
    drop(t);
    t.w = width;
    t.h = height;
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint) GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint) GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint) GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        error = "the graphics card refuses a picture of " + std::to_string(width) + " x " + std::to_string(height);
        return false;
    }
    return true;
}

void FlatDrawing::drop(Target& t)
{
    if (t.fbo != 0) {
        glDeleteFramebuffers(1, &t.fbo);
        glDeleteTextures(1, &t.tex);
    }
    t = {};
}

bool FlatDrawing::resize(int width, int height, std::string& error)
{
    if (width == w && height == h)
        return true;
    w = width;
    h = height;
    const int qw = std::max(1, w / 4), qh = std::max(1, h / 4);
    if (!target(board, w, h, error) || !target(glowA, qw, qh, error) || !target(glowB, qw, qh, error) || !target(output, w, h, error)) {
        w = h = 0;
        return false;
    }
    for (Pending& p : pending) {
        if (p.fence != nullptr)
            glDeleteSync(p.fence);
        p.fence = nullptr;
        if (p.buffer == 0)
            glGenBuffers(1, &p.buffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, p.buffer);
        glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr) w * h * 4, nullptr, GL_STREAM_READ);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    had = asked = 0;
    return true;
}

/// `from` seen whole through `p` into `to` (the bloom's steps).
void FlatDrawing::pass(const Program& p, const Target& to, const Target& from, float stepX, float stepY)
{
    glBindFramebuffer(GL_FRAMEBUFFER, to.fbo);
    glViewport(0, 0, to.w, to.h);
    glUseProgram(p.id);
    glUniform2f(p.whole, 1.0f, 1.0f);
    glUniform4f(p.place, 0.0f, 0.0f, 1.0f, 1.0f);
    glUniform2f(glGetUniformLocation(p.id, "texel"), stepX, stepY);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, from.tex);
    glBindVertexArray(empty);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void FlatDrawing::draw(pfobs::KeyboardPicture& picture, const pfobs::KeyboardSettings& look, double seconds, bool transparent)
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, board.fbo);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    Paper paper(*this);
    picture.draw(look, paper, seconds);

    // As OBS shows it (keyboard_source.cpp, drawWithBloom): its bright coloured parts at a quarter of its size, blurred twice each way,
    // and added over it.
    glDisable(GL_BLEND);
    if (look.bloom > 0) {
        pass(bright, glowA, board, 1.5f / (float) w, 1.5f / (float) h);
        for (int i = 0; i < 2; ++i) {
            pass(blur, glowB, glowA, 1.2f / (float) glowA.w, 0.0f);
            pass(blur, glowA, glowB, 0.0f, 1.2f / (float) glowA.h);
        }
    }
    if (transparent) {
        glBindFramebuffer(GL_FRAMEBUFFER, output.fbo);
        glClear(GL_COLOR_BUFFER_BIT);
    } else
        pass(ground, output, board, 0.0f, 0.0f);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // (premultiplied)
    pass(image, output, board, 0.0f, 0.0f);
    if (look.bloom > 0) {
        glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(bloom.id);
        glUniform1f(glGetUniformLocation(bloom.id, "bloom_gain"), 1.6f * (float) look.bloom / 100.0f);
        pass(bloom, output, glowA, 0.0f, 0.0f);
    }
}

void FlatDrawing::request()
{
    Pending& p = pending[asked % pending.size()];
    if (p.fence != nullptr) { // never taken: dropped
        glDeleteSync(p.fence);
        p.fence = nullptr;
        had = std::max<std::uint64_t>(had, asked - pending.size() + 1);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, output.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, p.buffer);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    p.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    ++asked;
}

bool FlatDrawing::fetch(std::uint8_t* pixels, bool finish)
{
    if (had == asked)
        return false;
    Pending& p = pending[had % pending.size()];
    if (glClientWaitSync(p.fence, GL_SYNC_FLUSH_COMMANDS_BIT, finish ? 2'000'000'000ull : 0ull) == GL_TIMEOUT_EXPIRED)
        return false;
    glDeleteSync(p.fence);
    p.fence = nullptr;
    ++had;
    const std::size_t bytes = (std::size_t) w * (std::size_t) h * 4;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, p.buffer);
    const void* data = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr) bytes, GL_MAP_READ_BIT);
    if (data != nullptr && pixels != nullptr)
        std::memcpy(pixels, data, bytes);
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return data != nullptr;
}

} // namespace pf::stage
