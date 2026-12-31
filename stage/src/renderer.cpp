// SPDX-License-Identifier: AGPL-3.0-or-later

#include "renderer.hpp"

#include "noise.hpp"
#include "stage_hand.hpp"
#include "stage_shaders.hpp"

#include <pianoforge/skin_tints.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace pf::stage {

namespace {

#if defined(__EMSCRIPTEN__) // in a web page (WebGL 2, gl_web.cpp): the same shaders, in its own version of their language
constexpr bool kWeb = true;
constexpr const char* kShaderHead = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\n";
#else
constexpr bool kWeb = false;
constexpr const char* kShaderHead = "#version 410 core\n";
#endif

constexpr int kMaxShining = 24; // (keys at once: ten fingers', and those that fade)
constexpr float kAirLow = -1.0f, kAirHigh = 15.0f; // the heights that the waves' picture is of (common.glsl)

struct FrameBlock {
    float viewProjection[16], mirrorProjection[16];
    float eye[4], area[4], misc[4], look[4], mood[4], pulse[4], place[4], skin[4], palm[4], lampAt[pf::StageLight::kLamps][4], lampLight[pf::StageLight::kLamps][4], roomLight[4];
};

struct PlaceBlock { float standing[4], facing[4], framing[4], flash[4], spread[4], happening[16][4]; };

/// Numbers between 0 and 1 spread evenly, whatever their count (Halton's sequence).
float spread(int i, int base)
{
    float f = 1.0f, r = 0.0f;
    for (; i > 0; i /= base) {
        f /= (float) base;
        r += f * (float) (i % base);
    }
    return r;
}

} // namespace

Renderer::~Renderer()
{
    if (pKeys == 0)
        return;
    dropSized();
    for (GLuint p : { pKeys, pPanel, pNote, pLiving, pFlat, pKeyLight, pSprite, pResolve, pDown, pUp, pFinal, pDrawn, pTurn, pHand, pHandShade, pSkin, pAir, pWaves, pWindow, pOutline })
        glDeleteProgram(p);
    for (PlaceShaders& p : pPlaces)
        drop(p);
    drop(pPicturePlace);
    for (OwnPlace& o : ownPlaces)
        forget(o);
    for (OwnVideo& o : ownVideos)
        drop(o);
    for (OwnPicture& o : ownPictures)
        if (o.tex != 0)
            glDeleteTextures(1, &o.tex);
    glDeleteQueries(8, &ownTimes[0][0]);
    const GLuint buffers[] = { meshBuffer, meshIndex, instances, spriteBuffer, frameBlock, lightBlock, handBlock, skinBuffer, skinIndex, skinBlock, waveBlock, placeBlock };
    glDeleteBuffers(12, buffers);
    const GLuint arrays[] = { meshVao, spriteVao, emptyVao, skinVao };
    glDeleteVertexArrays(4, arrays);
    glDeleteFramebuffers(1, &keyLightFbo);
    glDeleteTextures(2, keyLight);
    glDeleteFramebuffers(1, &handShadeFbo);
    glDeleteTextures(2, handShade);
    glDeleteFramebuffers(1, &airFbo);
    glDeleteTextures(2, air);
    glDeleteTextures(1, &cloud);
    glDeleteQueries(4, queries);
}

/// Asks for a program, without waiting for it: the driver may compile several at once (GL_KHR_parallel_shader_compile).
GLuint Renderer::program(const char* vertex, const char* fragment)
{
    const GLuint p = glCreateProgram();
    for (const auto& [kind, body] : { std::pair { GL_VERTEX_SHADER, vertex }, std::pair { GL_FRAGMENT_SHADER, fragment } }) {
        const GLuint s = glCreateShader(kind);
        const char* parts[3] = { kShaderHead, shaders::common, body };
        glShaderSource(s, 3, parts, nullptr);
        glCompileShader(s);
        glAttachShader(p, s);
        glDeleteShader(s); // (once the program is)
    }
    glLinkProgram(p);
    return p;
}

/// Waits for a program that was asked for; says what is wrong with it, if anything is and nothing was before.
void Renderer::settle(GLuint p, std::string& error)
{
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok == 0 && error.empty()) {
        char log[16384] {}; // (Mesa's warnings come before the error)
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        error = std::string("the shaders do not link: ") + log;
        GLuint parts[2] {};
        GLsizei count = 0;
        glGetAttachedShaders(p, 2, &count, parts);
        for (GLsizei i = 0; i < count; ++i) {
            glGetShaderiv(parts[i], GL_COMPILE_STATUS, &ok);
            if (ok == 0) {
                glGetShaderInfoLog(parts[i], sizeof log, nullptr, log);
                error = std::string("a shader does not compile: ") + log;
            }
        }
    }
    const char* const blocks[] = { "FrameBlock", "LightBlock", "HandBlock", "SkinBlock", "WaveBlock", "PlaceBlock" };
    for (GLuint i = 0; i < std::size(blocks); ++i)
        if (const GLuint b = glGetUniformBlockIndex(p, blocks[i]); b != ~0u)
            glUniformBlockBinding(p, b, i);
}

void Renderer::ask()
{
    using namespace shaders;
    if (pKeys != 0)
        return;
    GLint many = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &many);
    for (GLint e = 0; e < many; ++e)
        if (const auto* name = (const char*) glGetStringi(GL_EXTENSIONS, (GLuint) e); name != nullptr && std::strstr(name, "parallel_shader_compile") != nullptr)
            compilesAside = glMaxShaderCompilerThreadsKHR != nullptr;
    if (compilesAside) // NVIDIA's does nothing aside until it is told to: 3.7 s then for all of these the first time, 6.1 before
        glMaxShaderCompilerThreadsKHR(4);
    pKeys = program(box_vert, (std::string(hands_common) + keys_frag).c_str());
    if (!kWeb)
        want(~0u);
    pFlat = program(flat_vert, flat_frag);
    pKeyLight = program(screen_vert, (std::string(hands_common) + keylight_frag).c_str());
    pSprite = program(sprite_vert, sprite_frag);
    pResolve = program(screen_vert, resolve_frag);
    pDown = program(screen_vert, down_frag);
    pUp = program(screen_vert, up_frag);
    pFinal = program(screen_vert, final_frag);
    pTurn = program(screen_vert, turn_frag);
    pHandShade = program(screen_vert, (std::string(hands_common) + handshade_frag).c_str());
    pAir = program(screen_vert, air_frag);
    pWaves = program(waves_vert, waves_frag);
    pWindow = program(panel_vert, window_frag);
    pOutline = program(screen_vert, outline_frag);
}

bool Renderer::arrived() const
{
    for (const GLuint p : { pKeys, pFlat, pKeyLight, pSprite, pResolve, pDown, pUp, pFinal, pTurn, pHandShade, pAir, pWaves, pWindow, pOutline })
        if (!compiled(p))
            return false;
    return true;
}

/// Asks for what only some pictures are drawn with, if it was not.
void Renderer::want(unsigned some)
{
    using namespace shaders;
    const auto wanted = [some](unsigned one, GLuint p) { return (some & one) != 0 && p == 0; };
    if (wanted(somePanel, pPanel))
        pPanel = program(panel_vert, panel_frag);
    if (wanted(someNotes, pNote))
        pNote = program(box_vert, note_frag);
    if (wanted(someLiving, pLiving))
        pLiving = program(box_vert, living_frag);
    if (wanted(someDrawn, pDrawn))
        pDrawn = program(box_vert, drawn_frag);
    if (wanted(someTiles, pTile))
        pTile = program(box_vert, tile_frag);
    if (wanted(someLanes, pLanes))
        pLanes = program(panel_vert, lanes_frag);
    if (wanted(someGlassHands, pHand))
        pHand = program(hand_vert, (std::string(hands_common) + hand_frag).c_str());
    if (wanted(someFlesh, pSkin))
        pSkin = program((std::string(hands_common) + skin_vert).c_str(), (std::string(hands_common) + skin_frag).c_str());
}

bool Renderer::has(unsigned some)
{
    if ((some & ~there) == 0)
        return true;
    want(some);
    bool all = true;
    for (const auto& [one, p] : { std::pair { (unsigned) someNotes, pNote }, { (unsigned) somePanel, pPanel }, { (unsigned) someLiving, pLiving },
                                  { (unsigned) someDrawn, pDrawn }, { (unsigned) someTiles, pTile }, { (unsigned) someLanes, pLanes }, { (unsigned) someGlassHands, pHand }, { (unsigned) someFlesh, pSkin } }) {
        if ((some & ~there & one) == 0)
            continue;
        if (!compiled(p)) {
            all = false;
            continue;
        }
        settle(p, wrong);
        there |= one;
    }
    return all;
}

bool Renderer::start(std::string& error)
{
    ask();
    for (const GLuint p : { pKeys, pPanel, pNote, pLiving, pDrawn, pTile, pLanes, pFlat, pKeyLight, pSprite, pResolve, pDown, pUp, pFinal, pTurn, pHandShade, pHand, pSkin, pAir, pWaves, pWindow, pOutline })
        if (p != 0)
            settle(p, error); // (asked for all together, then waited for)
    if (!kWeb)
        there = ~0u;
    if (error.empty() && !scan.read(kHandScan, kHandScanBytes))
        error = "the hand's scan is not whole";
    if (!error.empty())
        return false;

    // The rounded box: each face a grid whose first half belongs to one corner and the second to the other, so that
    // stretching it moves the corners apart and leaves them round.
    constexpr int k = 4, side = 2 * (k + 1);
    std::vector<float> vertices;
    std::vector<std::uint16_t> indices;
    for (int face = 0; face < 6; ++face) {
        const int axis = face / 2;
        const float out = (face & 1) != 0 ? 1.0f : -1.0f;
        const auto first = (std::uint16_t) (vertices.size() / 6);
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i) {
                const auto place = [](int a, float& at, float& corner) {
                    corner = a <= k ? -1.0f : 1.0f;
                    const float t = a <= k ? (float) (a - k) / k : (float) (a - k - 1) / k;
                    at = std::tan(t * 0.7853982f);
                };
                float n[3], c[3];
                place(i, n[(axis + 1) % 3], c[(axis + 1) % 3]);
                place(j, n[(axis + 2) % 3], c[(axis + 2) % 3]);
                n[axis] = out;
                c[axis] = out;
                const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                for (float v : c) vertices.push_back(v);
                for (float v : n) vertices.push_back(v / l);
            }
        for (int j = 0; j + 1 < side; ++j)
            for (int i = 0; i + 1 < side; ++i) {
                const auto a = (std::uint16_t) (first + j * side + i), b = (std::uint16_t) (a + 1), c = (std::uint16_t) (a + side), d = (std::uint16_t) (c + 1);
                if (out > 0) for (std::uint16_t v : { a, b, d, a, d, c }) indices.push_back(v);
                else for (std::uint16_t v : { a, d, b, a, c, d }) indices.push_back(v);
            }
    }
    meshCount = (int) indices.size();
    glGenVertexArrays(1, &meshVao);
    glGenVertexArrays(1, &spriteVao);
    glGenVertexArrays(1, &emptyVao);
    for (GLuint* b : { &meshBuffer, &meshIndex, &instances, &spriteBuffer, &frameBlock, &lightBlock, &handBlock, &waveBlock, &placeBlock })
        glGenBuffers(1, b);
    glBindVertexArray(meshVao);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (vertices.size() * sizeof(float)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, meshIndex);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (indices.size() * 2), indices.data(), GL_STATIC_DRAW);
    const auto attribute = [](GLuint at, int size, std::size_t stride, std::size_t offset, GLuint divisor) {
        glEnableVertexAttribArray(at);
        glVertexAttribPointer(at, size, GL_FLOAT, 0, (GLsizei) stride, reinterpret_cast<const void*>(offset));
        glVertexAttribDivisor(at, divisor);
    };
    attribute(0, 3, 24, 0, 0);
    attribute(1, 3, 24, 12, 0);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    static_assert(sizeof(Box) == 64 && sizeof(Sprite) == 48 && sizeof(Light) == 32);
    for (GLuint i = 0; i < 4; ++i)
        attribute(2 + i, 4, sizeof(Box), i * 16, 1);
    glBindVertexArray(spriteVao);
    glBindBuffer(GL_ARRAY_BUFFER, spriteBuffer);
    for (GLuint i = 0; i < 3; ++i)
        attribute(i, 4, sizeof(Sprite), i * 16, 1);
    glBindVertexArray(0);
    glBindBuffer(GL_UNIFORM_BUFFER, frameBlock);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameBlock), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, lightBlock);
    glBufferData(GL_UNIFORM_BUFFER, 2 * (kMaxLights + kMaxShining) * 16, nullptr, GL_DYNAMIC_DRAW);
    static_assert(sizeof(HandShape) == 41 * 16);
    glBindBuffer(GL_UNIFORM_BUFFER, handBlock);
    glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(HandShape), nullptr, GL_DYNAMIC_DRAW);
    static_assert(sizeof(Wave) == 48);
    glBindBuffer(GL_UNIFORM_BUFFER, waveBlock);
    glBufferData(GL_UNIFORM_BUFFER, kMaxWaves * sizeof(Wave), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, placeBlock);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(PlaceBlock), nullptr, GL_DYNAMIC_DRAW);
    const GLuint blocks[] = { frameBlock, lightBlock, handBlock, 0, waveBlock, placeBlock }; // (settle()'s numbers; a browser wants them all there)
    for (GLuint i = 0; i < std::size(blocks); ++i)
        if (blocks[i] != 0)
            glBindBufferBase(GL_UNIFORM_BUFFER, i, blocks[i]);

    // The scan the hands of flesh are made from, and where its bones go.
    glGenVertexArrays(1, &skinVao);
    for (GLuint* b : { &skinBuffer, &skinIndex, &skinBlock })
        glGenBuffers(1, b);
    glBindVertexArray(skinVao);
    glBindBuffer(GL_ARRAY_BUFFER, skinBuffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (scan.pointCount * sizeof(HandScan::Point)), scan.points, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, skinIndex);
    const std::vector<std::uint16_t> lighter = scan.lighter(); // (after the others, in the same buffer)
    lighterCount = (int) lighter.size();
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (scan.indexCount + lighter.size()) * 2, nullptr, GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (GLsizeiptr) scan.indexCount * 2, scan.indices);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, (GLintptr) scan.indexCount * 2, (GLsizeiptr) lighter.size() * 2, lighter.data());
    const auto whole_ = [](GLuint at, GLenum kind, std::size_t offset) {
        glEnableVertexAttribArray(at);
        glVertexAttribPointer(at, 4, kind, 0, (GLsizei) sizeof(HandScan::Point), reinterpret_cast<const void*>(offset));
    };
    whole_(0, GL_SHORT, offsetof(HandScan::Point, place));
    whole_(1, GL_BYTE, offsetof(HandScan::Point, normal));
    whole_(2, GL_UNSIGNED_BYTE, offsetof(HandScan::Point, bones));
    whole_(3, GL_UNSIGNED_BYTE, offsetof(HandScan::Point, weights));
    whole_(4, GL_SHORT, offsetof(HandScan::Point, skin));
    glBindVertexArray(0);
    glBindBuffer(GL_UNIFORM_BUFFER, skinBlock);
    glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(HandBones), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 3, skinBlock);

    constexpr int kCloud = 64;
    const auto cube = noiseCube(kCloud);
    glGenTextures(1, &cloud);
    glBindTexture(GL_TEXTURE_3D, cloud);
    glTexImage3D(GL_TEXTURE_3D, 0, (GLint) GL_RGBA16F, kCloud, kCloud, kCloud, 0, GL_RGBA, GL_FLOAT, cube.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, (GLint) GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, (GLint) GL_LINEAR);
    for (GLenum side_ : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R })
        glTexParameteri(GL_TEXTURE_3D, side_, (GLint) GL_REPEAT);

    const auto pair = [](GLuint& fbo, GLuint* textures, int wide, int deep) { // for the white keys and for the black ones
        glGenFramebuffers(1, &fbo);
        glGenTextures(2, textures);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        for (GLuint i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, (GLint) GL_RGBA16F, wide, deep, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint) GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint) GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, textures[i], 0);
        }
        const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1 };
        glDrawBuffers(2, both);
    };
    pair(keyLightFbo, keyLight, kLightWidth, kLightDepth);
    pair(handShadeFbo, handShade, kShadeWidth, kShadeDepth);
    pair(airFbo, air, kAirWidth, kAirHeight);
    glGenQueries(4, queries);
    glGenQueries(8, &ownTimes[0][0]);
    return true;
}

bool Renderer::target(Target& t, int width, int height, GLenum format, bool mips, std::string& error)
{
    drop(t);
    t.w = width;
    t.h = height;
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint) format, width, height, 0, GL_RGBA, format == GL_RGBA8 ? GL_UNSIGNED_BYTE : GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) (mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint) GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint) GL_CLAMP_TO_EDGE);
    if (mips)
        glGenerateMipmap(GL_TEXTURE_2D);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        error = "the graphics card refuses a picture of " + std::to_string(width) + " x " + std::to_string(height);
        return false;
    }
    return true;
}

void Renderer::drop(Target& t)
{
    if (t.fbo != 0) {
        glDeleteFramebuffers(1, &t.fbo);
        glDeleteTextures(1, &t.tex);
    }
    t = {};
}

void Renderer::dropSized()
{
    for (Target* t : { &flat, &mirrorKeys, &opaque, &picture, &sum, &output, &before, &turned, &place, &placeOnce, &distant, &placeSoft, &far_[0].seen, &far_[0].next, &far_[1].seen, &far_[1].next })
        drop(*t);
    for (FarAway& f : far_)
        f = {};
    for (Target& t : bloom)
        drop(t);
    bloom.clear();
    if (msFbo != 0) {
        glDeleteFramebuffers(1, &msFbo);
        if (kWeb)
            glDeleteRenderbuffers(1, &msColour);
        else
            glDeleteTextures(1, &msColour);
        const GLuint depths[2] = { msDepth, mirrorDepth };
        glDeleteRenderbuffers(2, depths);
        msFbo = 0;
    }
    for (Pending& p : pending) {
        if (p.fence != nullptr)
            glDeleteSync(p.fence);
        glDeleteBuffers(1, &p.buffer);
    }
    pending.clear();
    asked = had = 0;
}

bool Renderer::resize(int width, int height, float smoothing, std::string& error)
{
    const int level = std::clamp((int) (smoothing + 0.5f), 0, 4);
    GLint most = 4, colours = 4;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &colours);
    const int points = std::min(level == 0 ? 1 : (level & 1) != 0 ? 4 : 8, (int) std::min(most, colours));
    whole = level >= 3;
    if (width == w && height == h && points == samples && msFbo != 0)
        return true;
    dropSized();
    samples = points;
    w = width;
    h = height;
    const int hw = std::max(1, w / 2), hh = std::max(1, h / 2);
    // The notes' plane is about as wide or as tall as the picture: its own has the same way up.
    const bool tall = h > w;
    if (!target(flat, tall ? 1024 : 2048, tall ? 2048 : 1024, GL_RGBA16F, true, error) || !target(mirrorKeys, hw, hh, GL_RGBA16F, true, error) || !target(opaque, w, h, GL_RGBA16F, false, error)
        || !target(picture, w, h, GL_RGBA16F, false, error) || !target(sum, w, h, GL_RGBA32F, false, error) || !target(output, w, h, GL_RGBA8, false, error)
        || !target(place, w, h, GL_RGBA16F, false, error) || !target(placeOnce, w, h, GL_RGBA16F, false, error) || !target(distant, w, h, GL_RGBA16F, false, error)
        || !target(before, w, h, GL_RGBA16F, false, error) || !target(turned, w, h, GL_RGBA16F, false, error))
        return false;
    glGenRenderbuffers(1, &mirrorDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, mirrorDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 0, GL_DEPTH_COMPONENT24, hw, hh);
    glBindFramebuffer(GL_FRAMEBUFFER, mirrorKeys.fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, mirrorDepth);

    glGenFramebuffers(1, &msFbo);
    glGenRenderbuffers(1, &msDepth);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    if (kWeb) { // (no shader reads such a picture there: the browser makes its points one)
        glGenRenderbuffers(1, &msColour);
        glBindRenderbuffer(GL_RENDERBUFFER, msColour);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColour);
    } else {
        glGenTextures(1, &msColour);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msColour);
        glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, samples, GL_RGBA16F, w, h, 1);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, msColour, 0);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        error = "the graphics card refuses a smoothed picture of " + std::to_string(w) + " x " + std::to_string(h);
        return false;
    }
    for (int bw = w / 2, bh = h / 2; (int) bloom.size() < 7 && bw >= 8 && bh >= 8; bw /= 2, bh /= 2) {
        bloom.emplace_back();
        if (!target(bloom.back(), bw, bh, GL_RGBA16F, false, error))
            return false;
    }
    if (kWeb) // (its picture is shown where it is: show())
        return true;
    pending.resize(3);
    for (Pending& p : pending) {
        glGenBuffers(1, &p.buffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, p.buffer);
        glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr) w * h * 4, nullptr, GL_STREAM_READ);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return true;
}

void Renderer::use(GLuint p) { glUseProgram(p); }

void Renderer::image(GLuint p, const char* name, int unit, GLuint texture, GLenum kind)
{
    glActiveTexture(GL_TEXTURE0 + (GLenum) unit);
    glBindTexture(kind, texture);
    glUniform1i(glGetUniformLocation(p, name), unit);
}

void Renderer::boxes(const std::vector<Box>& list, bool asSquares)
{
    if (list.empty())
        return;
    glBindVertexArray(meshVao);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (list.size() * sizeof(Box)), list.data(), GL_STREAM_DRAW);
    if (asSquares)
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei) list.size());
    else
        glDrawElementsInstanced(GL_TRIANGLES, meshCount, GL_UNSIGNED_SHORT, nullptr, (GLsizei) list.size());
}

/// The hands of flesh, among the keys and before the notes. One that comes or goes is seen through, but not through itself:
/// its depth is drawn first.
void Renderer::flesh(const Frame& f, int mirror)
{
    use(pSkin);
    image(pSkin, "notesPicture", 0, flat.tex);
    image(pSkin, "cloud", 1, cloud, GL_TEXTURE_3D);
    image(pSkin, "lightWhite", 2, keyLight[0]);
    image(pSkin, "handsWhite", 3, handShade[0]);
    glUniform1i(glGetUniformLocation(pSkin, "mirror"), mirror);
    glBindVertexArray(skinVao);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    const bool light = lighterHands && lighterCount > 0;
    const auto drawn = [&] {
        glDrawElementsInstanced(GL_TRIANGLES, light ? lighterCount : (GLsizei) scan.indexCount, GL_UNSIGNED_SHORT,
                                reinterpret_cast<const void*>(light ? (std::size_t) scan.indexCount * 2 : 0), 1);
    };
    for (int i = 0; i < 2; ++i) {
        const HandShape& s = f.hands[(std::size_t) i];
        if (s.colour[3] <= 0.0f)
            continue;
        glUniform1i(glGetUniformLocation(pSkin, "which"), i);
        glFrontFace((s.back[3] < 0.0f) != (mirror == 1) ? GL_CW : GL_CCW); // (a left one is a right one in a mirror)
        if (s.colour[3] < 1.0f) {
            glColorMask(0, 0, 0, 0);
            drawn();
            glColorMask(1, 1, 1, 1);
            glDepthFunc(GL_LEQUAL);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
        drawn();
        glDepthFunc(GL_LESS);
        glDisable(GL_BLEND);
    }
    glFrontFace(GL_CCW);
}

/// The waves of the strikes in the air they share, for all that is in it.
void Renderer::shareAir(const Frame& f, Mood mood, const Camera& camera)
{
    glBindFramebuffer(GL_FRAMEBUFFER, airFbo);
    glViewport(0, 0, kAirWidth, kAirHeight);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (f.waves.empty())
        return;
    auto& r = airReach = { 1e9f, -1e9f, kAirLow, kAirLow };
    for (const Wave& w : f.waves) { // (a front begins a little before itself)
        const float far = w.radius + 2.0f * w.thick;
        r = { std::min(r[0], w.x - far), std::max(r[1], w.x + far), r[2], std::max(r[3], w.y + far) };
    }
    const float across = (float) kAirWidth / (camera.right_ - camera.left), up = (float) kAirHeight / (kAirHigh - kAirLow);
    const auto within = [](float at, int size) { return std::clamp((int) at, 0, size); };
    const int x0 = within((r[0] - camera.left) * across, kAirWidth), x1 = within((r[1] - camera.left) * across + 1.0f, kAirWidth), y1 = within((r[3] - kAirLow) * up + 1.0f, kAirHeight);
    if (x1 <= x0 || y1 <= 0)
        return;
    glBindBuffer(GL_UNIFORM_BUFFER, waveBlock);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr) (f.waves.size() * sizeof(Wave)), f.waves.data());
    glBindBufferBase(GL_UNIFORM_BUFFER, 4, waveBlock);
    glViewport(x0, 0, x1 - x0, y1);
    use(pAir);
    const bool ripples = mood == Mood::water || mood == Mood::tide || mood == Mood::concert, joined = mood == Mood::neon || mood == Mood::magic, lines = joined || mood == Mood::summer || mood == Mood::comet;
    glUniform4f(glGetUniformLocation(pAir, "air_"), (float) f.waves.size(), 0.8f, ripples ? 1.0f : 0.0f, joined ? 2.0f : lines ? 1.0f : 0.0f);
    glUniform4f(glGetUniformLocation(pAir, "part"), (float) x0 / kAirWidth, 0.0f, (float) (x1 - x0) / kAirWidth, (float) y1 / kAirHeight);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

namespace {
const char* textOf(Mood mood)
{
    using namespace shaders;
    switch (mood) {
    case Mood::water: return place_water_frag;
    case Mood::fire: return place_fire_frag;
    case Mood::nature: return place_nature_frag;
    case Mood::cosmos: return place_cosmos_frag;
    case Mood::storm: return place_storm_frag;
    case Mood::ice: return place_ice_frag;
    case Mood::gold: return place_gold_frag;
    case Mood::neon: return place_neon_frag;
    case Mood::blossom: return place_blossom_frag;
    case Mood::summer: return place_summer_frag;
    case Mood::festival: return place_festival_frag;
    case Mood::comet: return place_comet_frag;
    case Mood::magic: return place_magic_frag;
    case Mood::aura: return place_aura_frag;
    case Mood::concert: return place_concert_frag;
    default: return place_tide_frag;
    }
}
} // namespace

/// Asks for the shaders of a mood's place, which are not made before it is wanted (sixteen of them would be a long start).
/// One text gives them all: `place()` what is near, `beyond()` what is far, `mapped()` the ground.
void Renderer::prepare(Mood mood)
{
    using namespace shaders;
    PlaceShaders& p = pPlaces[(std::size_t) mood];
    if (p.asked || sober(mood))
        return;
    p.asked = true;
    const std::string body = std::string(place_common) + textOf(mood);
    p.near_ = program(panel_vert, body.c_str());
    if (body.find("vec4 beyond(vec3 d)\n{") != std::string::npos)
        p.far_ = program(screen_vert, ("#define FAR\n" + body).c_str());
    if (body.find("vec4 mapped(vec2 at)\n{") != std::string::npos)
        p.draws = program(screen_vert, ("#define GROUND\n" + body).c_str());
}

/// Whether a mood can be shown without making anybody wait: its shaders take one to three seconds the first time ever (the
/// driver keeps them afterwards). Most of it is done aside; what is left, a quarter to half a second, is `placeShaders`'s. A driver
/// that cannot compile aside does it all at once.
bool Renderer::ready(Mood mood)
{
    prepare(mood);
    const PlaceShaders& p = pPlaces[(std::size_t) mood];
    return sober(mood) || p.made || compiled(p);
}

bool Renderer::compiled(const PlaceShaders& p) const
{
    return compiled(p.near_) && compiled(p.far_) && compiled(p.draws);
}

bool Renderer::compiled(GLuint one) const
{
    GLint done = 1;
    if (compilesAside && one != 0)
        glGetProgramiv(one, GL_COMPLETION_STATUS_KHR, &done);
    return done != 0;
}

/// The shaders of a mood's place, waited for if they must be; its ground, drawn here once and for all.
Renderer::PlaceShaders& Renderer::placeShaders(Mood mood)
{
    prepare(mood);
    PlaceShaders& p = pPlaces[(std::size_t) mood];
    if (p.made)
        return p;
    p.made = true;
    std::string error;
    for (const GLuint one : { p.near_, p.far_, p.draws })
        if (one != 0)
            settle(one, error);
    if (!error.empty()) {
        wrong = std::string(kMoodNames[(std::size_t) mood]) + ": " + error;
        std::fprintf(stderr, "%s\n", wrong.c_str());
    }
    layGround(p);
    return p;
}

/// The ground of a place that has one, drawn once and for all.
void Renderer::layGround(PlaceShaders& p)
{
    std::string error;
    if (p.draws != 0) {
        if (target(p.ground, 1024, 1024, GL_RGBA32F, false, error)) {
            glBindFramebuffer(GL_FRAMEBUFFER, p.ground.fbo);
            glViewport(0, 0, p.ground.w, p.ground.h);
            use(p.draws);
            image(p.draws, "cloud", 0, cloud, GL_TEXTURE_3D);
            glBindVertexArray(emptyVao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDeleteProgram(p.draws);
        p.draws = 0;
    }
}

/// What is far away in a place, as it is now or was a moment ago.
Renderer::FarAway& Renderer::farAway(int mood, double now, double pace, PlaceShaders& with, const void* frame, std::size_t frameSize, const void* placed, std::size_t placeSize, std::array<float, 4> range)
{
    constexpr int kStrips = 48;
    FarAway* found = nullptr;
    for (FarAway& f : far_)
        if (f.mood == mood)
            found = &f;
    if (found == nullptr)
        found = far_[0].used <= far_[1].used ? &far_[0] : &far_[1];
    FarAway& f = *found;
    f.used = placesDrawn;
    const int fw = std::min(w + w / 3, 4096), fh = std::clamp((int) ((float) fw * (range[2] - range[1]) / (2.0f * range[0])), 64, 4096);
    const bool anew = f.mood != mood || f.range != range || f.seen.w != fw || f.seen.h != fh || std::fabs(now - f.from) > 2.0 * std::max(1.0, pace);
    std::string error;
    if (f.seen.w != fw || f.seen.h != fh) {
        target(f.seen, fw, fh, GL_RGBA16F, false, error);
        target(f.next, fw, fh, GL_RGBA16F, false, error);
    }
    f.mood = mood;
    f.range = range;
    if (anew)
        f.strips = 0;
    if (f.strips == 0) {
        f.from = now;
        f.frame.assign((const unsigned char*) frame, (const unsigned char*) frame + frameSize);
        f.place.assign((const unsigned char*) placed, (const unsigned char*) placed + placeSize);
        FrameBlock b;
        std::memcpy(&b, f.frame.data(), sizeof b);
        b.misc[1] = (float) fw;
        b.misc[2] = (float) fh;
        std::memcpy(f.frame.data(), &b, sizeof b);
    }
    const auto share = [&](const void* a, const void* b) {
        glBindBuffer(GL_UNIFORM_BUFFER, frameBlock);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr) frameSize, a);
        glBindBuffer(GL_UNIFORM_BUFFER, placeBlock);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr) placeSize, b);
    };
    share(f.frame.data(), f.place.data());
    glBindFramebuffer(GL_FRAMEBUFFER, f.next.fbo);
    glViewport(0, 0, fw, fh);
    use(with.far_);
    image(with.far_, "cloud", 0, cloud, GL_TEXTURE_3D);
    image(with.far_, "map", 1, with.ground.tex);
    glBindVertexArray(emptyVao);
    glEnable(GL_SCISSOR_TEST);
    const int upTo = anew ? kStrips : f.strips + 1, left = fw * f.strips / kStrips;
    glScissor(left, 0, fw * upTo / kStrips - left, fh);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SCISSOR_TEST);
    f.strips = upTo;
    if (f.strips == kStrips) {
        std::swap(f.seen, f.next);
        f.strips = 0;
    }
    share(frame, placed);
    return f;
}

/// The place behind the piano, in a picture of its own: what flies far away in it, the place, what flies nearer.
void Renderer::drawPlace(const Frame& f, const Look& look, double now, const Camera& camera, const void* shared, std::size_t size)
{
    // Which: a mood's, one that somebody programmed, or a picture.
    const int which = placeOf(look);
    OwnPlace* const own = which == kOwnShader ? &ownPlace(look.tuned.place) : nullptr;
    const OwnVideo* const film = which == kOwnVideo ? ownVideo(look.tuned.picture) : nullptr;
    const OwnPicture* const still = which >= kMoods && film == nullptr ? ownPicture(look.tuned.picture) : nullptr;
    const GLuint picture_ = film != nullptr ? film->tex : still != nullptr ? still->tex : 0;
    const float pictureShape = film != nullptr ? film->shape : still != nullptr ? still->shape : 0.0f;
    PlaceShaders& with = own != nullptr ? own->shown : which >= kMoods ? picturePlace() : placeShaders((Mood) which);
    const int mood = own != nullptr ? 1000 + own->serial : which, coarse = own != nullptr ? own->coarse : 1;
    FrameBlock b {};
    std::memcpy(&b, shared, std::min(size, sizeof b));
    b.misc[0] = (float) std::fmod(placeClock(look, now), 3600.0); // (at its own pace)
    b.misc[1] = (float) place.w;
    b.misc[2] = (float) place.h;
    // The window's foot in the picture: over the ledge that the notes stand on.
    const auto& vp = b.viewProjection;
    const float deep = vp[3] * camera.eye.x + vp[7] * 0.2f + vp[11] * -0.1f + vp[15], high = vp[1] * camera.eye.x + vp[5] * 0.2f + vp[9] * -0.1f + vp[13];
    const float foot = std::clamp(0.5f + 0.5f * high / std::max(deep, 1e-3f), 0.0f, 0.8f), shape = (float) w / (float) h;
    const Scenery& from = f.scenery;
    PlaceBlock p { { from.eye.x, from.eye.y, from.eye.z, from.tall }, { std::cos(from.turn), std::sin(from.turn), from.level, from.energy }, { foot, shape, pictureShape, look.tuned.to.wander / 100.0f },
                   { from.flash.x, from.flash.y, from.flash.z, from.shown }, {}, {} };
    // What the far away covers: the window and what it may come to show as one sways and turns. How far down goes by steps of
    // the eye's height: following its sway, it would be another picture each time, and drawn whole (some 20 ms).
    std::array<float, 4> range { 0.5f * from.tall * shape / (1.0f - foot) * 1.05f + 0.16f, from.abyss ? -1.06f * from.tall * from.level - 0.03f : -(std::floor(from.eye.y / 76.0f) + 1.0f) / 30.0f - 0.03f, from.tall * (1.0f - from.level) * 1.05f + 0.05f, 0.0f };
    for (const FarAway& known : far_) { // the camera breathes: what is drawn already does, unless it is really another view
        float apart = 0.0f;
        for (std::size_t i = 0; i < range.size(); ++i)
            apart = std::max(apart, std::fabs(known.range[i] - range[i]));
        if (known.mood == mood && apart < 0.01f)
            range = known.range;
    }
    std::copy(range.begin(), range.end(), p.spread);
    static_assert(sizeof p.happening == sizeof from.happening);
    std::memcpy(p.happening, from.happening.data(), sizeof p.happening);
    glBindBuffer(GL_UNIFORM_BUFFER, placeBlock);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof p, &p);
    glBindBufferBase(GL_UNIFORM_BUFFER, 5, placeBlock);

    FrameBlock flying = b; // what flies there is already where it is seen, in the window's measure
    std::fill(std::begin(flying.viewProjection), std::end(flying.viewProjection), 0.0f);
    flying.viewProjection[0] = 2.0f * (1.0f - foot) / shape;
    flying.viewProjection[5] = 2.0f * (1.0f - foot);
    flying.viewProjection[13] = 2.0f * foot - 1.0f;
    flying.viewProjection[15] = 1.0f;
    const auto share = [&](const FrameBlock& block) {
        glBindBuffer(GL_UNIFORM_BUFFER, frameBlock);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof block, &block);
    };
    const auto fly = [&](const std::vector<Sprite>& list) {
        if (list.empty())
            return;
        share(flying);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        use(pSprite);
        image(pSprite, "notesPicture", 0, flat.tex);
        image(pSprite, "cloud", 1, cloud, GL_TEXTURE_3D);
        image(pSprite, "air", 2, air[0]);
        glBindVertexArray(spriteVao);
        glBindBuffer(GL_ARRAY_BUFFER, spriteBuffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (list.size() * sizeof(Sprite)), list.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei) list.size());
        glDisable(GL_BLEND);
    };
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    placesDrawn++;
    const bool timed = own != nullptr && !own->fresh;
    if (own != nullptr) { // what it takes, as the card says three pictures later
        if (const int of = own->serial * 4 + own->coarse; ownTimedFor != of) {
            ownTimedFor = of;
            ownTimed = 0;
        }
        if (timed)
            glQueryCounter(ownTimes[ownTimed & 3u][0], GL_TIMESTAMP);
    }
    const GLuint farther = with.far_ != 0 ? farAway(mood, b.misc[0], look.tuned.to.placePace / 100.0, with, &b, sizeof b, &p, sizeof p, range).seen.tex : 0;
    glBindFramebuffer(GL_FRAMEBUFFER, distant.fbo);
    glViewport(0, 0, distant.w, distant.h);
    glClear(GL_COLOR_BUFFER_BIT);
    fly(from.distant);

    const bool smooth = whole && samples > 1 && coarse == 1;
    glBindFramebuffer(GL_FRAMEBUFFER, smooth || coarse > 1 ? placeOnce.fbo : place.fbo);
    glViewport(0, 0, place.w / coarse, place.h / coarse);
    glClear(GL_COLOR_BUFFER_BIT);
    if (coarse > 1) {
        FrameBlock small = b;
        small.misc[1] = (float) (place.w / coarse);
        small.misc[2] = (float) (place.h / coarse);
        share(small);
    } else
        share(b);
    const GLuint shader = with.near_;
    use(shader);
    image(shader, "cloud", 0, cloud, GL_TEXTURE_3D);
    image(shader, "air", 1, air[0]);
    image(shader, "airLit", 2, air[1]);
    image(shader, "distant", 3, distant.tex);
    image(shader, "map", 4, with.ground.tex);
    image(shader, "farAway", 5, farther);
    if (which >= kMoods)
        image(shader, "picture", 6, picture_);
    glBindVertexArray(emptyVao);
    if (own != nullptr && own->fresh) {
        FrameBlock small = b;
        small.misc[1] = (float) std::max(1, w / 8);
        small.misc[2] = (float) std::max(1, h / 8);
        share(small);
        tryOwn(*own);
        share(b);
        glViewport(0, 0, place.w, place.h);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    if (own == nullptr || !own->heavy)
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (coarse > 1) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, placeOnce.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, place.fbo);
        glBlitFramebuffer(0, 0, place.w / coarse, place.h / coarse, 0, 0, place.w, place.h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, place.fbo);
        glViewport(0, 0, place.w, place.h);
    }
    if (timed) {
        glQueryCounter(ownTimes[ownTimed & 3u][1], GL_TIMESTAMP);
        if (++ownTimed >= 4) {
            GLuint64 at[2] {};
            for (int i = 0; i < 2; ++i)
                glGetQueryObjectui64v(ownTimes[ownTimed & 3u][i], GL_QUERY_RESULT, &at[i]);
            if (at[1] > at[0])
                weigh(*own, (float) ((double) (at[1] - at[0]) * 1e-6));
        }
    }
    if (smooth) { // its outlines
        glBindFramebuffer(GL_FRAMEBUFFER, place.fbo);
        use(pOutline);
        image(pOutline, "once", 0, placeOnce.tex);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    fly(from.nearby);
    std::memcpy(&b, shared, sizeof b);
    share(b);
    if (look.tuned.to.placeBlur > 0.0f) { // out of focus: from halves of it, which hold the light of many of its points
        std::string error;
        if (placeSoft.w != std::max(1, w / 2) || placeSoft.h != std::max(1, h / 2))
            target(placeSoft, std::max(1, w / 2), std::max(1, h / 2), GL_RGBA16F, true, error);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, place.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, placeSoft.fbo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, placeSoft.w, placeSoft.h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, placeSoft.tex);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
}

void Renderer::scene(const Frame& f, double now, const Look& look, const Camera& camera, float jx, float jy, float lx, float ly)
{
    const Mood mood = moodOf(look);
    const int behind = placeOf(look);
    if ((!sober(mood) || isPlace(behind)) && !camera.placed) { // the camera held by hand, hardly: what is in the notes' plane stays, the rest passes behind
        const float t = (float) std::fmod(now, 3600.0);
        lx += 0.55f * std::sin(0.31f * t) + 0.22f * std::sin(0.73f * t + 1.0f);
        ly += 0.30f * std::sin(0.23f * t + 2.0f) + 0.14f * std::sin(0.61f * t);
    }
    // What the frame's shaders share.
    FrameBlock b {};
    const auto vp = camera.viewProjection(jx, jy, lx, ly);
    std::copy(vp.begin(), vp.end(), b.viewProjection);
    for (int r = 0; r < 4; ++r) { // seen in the panel: z becomes twice the panel's less z
        for (int c = 0; c < 4; ++c)
            b.mirrorProjection[c * 4 + r] = c == 2 ? -vp[(std::size_t) (8 + r)] : vp[(std::size_t) (c * 4 + r)];
        b.mirrorProjection[12 + r] += 2.0f * kPanel * vp[(std::size_t) (8 + r)];
    }
    b.eye[0] = camera.eye.x + camera.right.x * lx + camera.up.x * ly;
    b.eye[1] = camera.eye.y + camera.right.y * lx + camera.up.y * ly;
    b.eye[2] = camera.eye.z + camera.right.z * lx + camera.up.z * ly;
    b.area[0] = camera.left;
    b.area[1] = camera.right_;
    b.area[2] = 0.0f;
    b.area[3] = camera.reach;
    b.misc[0] = (float) std::fmod(now, 3600.0);
    b.misc[1] = (float) w;
    b.misc[2] = (float) h;
    b.misc[3] = (float) f.lights.size();
    b.look[0] = look.reflection / 50.0f;
    b.look[1] = look.transparent ? 1.0f : 0.0f;
    b.look[2] = (float) flat.w / (camera.right_ - camera.left);
    b.look[3] = look.light / 60.0f;
    b.mood[0] = (float) (int) mood;
    b.mood[1] = camera.top * 1.1f;
    const float most = std::max({ f.pulse.x, f.pulse.y, f.pulse.z, 1e-6f }), shock = std::min(f.shock, 1.6f);
    b.pulse[0] = f.pulse.x / most * shock;
    b.pulse[1] = f.pulse.y / most * shock;
    b.pulse[2] = f.pulse.z / most * shock;
    b.pulse[3] = shock;
    b.place[0] = camera.placed ? 1.0f : 0.0f;
    b.place[1] = camera.fadeFrom;
    b.place[2] = camera.fadeTo;
    b.place[3] = look.flesh > 0.5f ? 1.0f : 0.0f;
    b.mood[2] = std::clamp(look.skin / 100.0f, 0.0f, 1.0f);
    const pf::SkinColour skin = pf::skinColour(look.skin, look.undertone), palm = pf::skinColour(look.skin * 0.55f, look.undertone * 0.6f - 12.0f); // (paler, and pinker)
    std::copy_n(std::array { skin.r, skin.g, skin.b, 0.0f }.data(), 4, b.skin);
    std::copy_n(std::array { palm.r, palm.g, palm.b, 0.0f }.data(), 4, b.palm);
    const pf::LitBy light = pf::litBy(look.lamp.own > 0.5f ? look.lamp : pf::moodLight((int) mood), now);
    for (int i = 0; i < light.count; ++i) {
        const pf::LitBy::Lamp& l = light.lamps[i];
        std::copy_n(l.at, 4, b.lampAt[i]);
        std::copy_n(std::array { l.light.r, l.light.g, l.light.b, l.wide }.data(), 4, b.lampLight[i]);
    }
    std::copy_n(std::array { light.rest.r, light.rest.g, light.rest.b, (float) light.count }.data(), 4, b.roomLight);
    std::vector<std::array<float, 8>> shining; // the keys that shine, for the hands over them
    for (const Box& k : f.boxes)
        if (k.kind < 1.5f && k.lit > 0.01f && (int) shining.size() < kMaxShining)
            shining.push_back({ k.centre[0], k.centre[1] + k.half[1] - 0.7f * k.extra[0], k.half[0], 2.0f * k.half[2], k.colour[0] * k.lit, k.colour[1] * k.lit, k.colour[2] * k.lit, 0.0f });
    b.palm[3] = (float) shining.size();
    glBindBuffer(GL_UNIFORM_BUFFER, frameBlock);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof b, &b);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, frameBlock);
    glBindBuffer(GL_UNIFORM_BUFFER, lightBlock);
    if (!f.lights.empty())
        glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr) (f.lights.size() * sizeof(Light)), f.lights.data());
    if (!shining.empty())
        glBufferSubData(GL_UNIFORM_BUFFER, 2 * kMaxLights * 16, (GLsizeiptr) (shining.size() * 32), shining.data());
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, lightBlock);
    glBindBuffer(GL_UNIFORM_BUFFER, handBlock);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof f.hands, f.hands.data());
    glBindBufferBase(GL_UNIFORM_BUFFER, 2, handBlock);

    // The notes in their plane.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindFramebuffer(GL_FRAMEBUFFER, flat.fbo);
    glViewport(0, 0, flat.w, flat.h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    use(pFlat);
    boxes(f.notes, true);
    glBindTexture(GL_TEXTURE_2D, flat.tex);
    glGenerateMipmap(GL_TEXTURE_2D);

    // The waves of what was struck, then the notes' light on the keys, and theirs.
    glDisable(GL_BLEND);
    shareAir(f, mood, camera);
    glBindFramebuffer(GL_FRAMEBUFFER, keyLightFbo);
    glViewport(0, 0, kLightWidth, kLightDepth);
    use(pKeyLight);
    image(pKeyLight, "airLit", 0, air[1]);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // And the hands' shade there.
    const bool handsThere = f.hands[0].colour[3] > 0.0f || f.hands[1].colour[3] > 0.0f;
    glBindFramebuffer(GL_FRAMEBUFFER, handShadeFbo);
    glViewport(0, 0, kShadeWidth, kShadeDepth);
    glClearColor(1, 1, 1, look.flesh > 0.5f ? 1.0f : 0.0f); // (no hand there: all the light, and no glow)
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(0, 0, 0, 0);
    if (handsThere) {
        use(pHandShade);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    const bool skinned = handsThere && look.flesh > 0.5f;
    if (skinned) {
        const HandBones moves[2] { bonesOf(f.hands[0], scan), bonesOf(f.hands[1], scan) };
        glBindBuffer(GL_UNIFORM_BUFFER, skinBlock);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof moves, moves);
        glBindBufferBase(GL_UNIFORM_BUFFER, 3, skinBlock);
    }

    const auto keyboard = [&](int mirror) {
        use(pKeys);
        image(pKeys, "notesPicture", 0, flat.tex);
        image(pKeys, "lightWhite", 1, keyLight[0]);
        image(pKeys, "lightBlack", 2, keyLight[1]);
        image(pKeys, "cloud", 3, cloud, GL_TEXTURE_3D);
        image(pKeys, "handsWhite", 4, handShade[0]);
        image(pKeys, "handsBlack", 5, handShade[1]);
        image(pKeys, "air", 6, air[0]);
        image(pKeys, "airLit", 7, air[1]);
        glUniform1i(glGetUniformLocation(pKeys, "mirror"), mirror);
        glUniform1i(glGetUniformLocation(pKeys, "keys"), 1);
        boxes(f.boxes, false);
    };
    const bool window = isPlace(behind) && !look.transparent;
    if (window)
        drawPlace(f, look, now, camera, &b, sizeof b);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(1);
    glEnable(GL_CULL_FACE);
    if (!look.transparent) {
        glBindFramebuffer(GL_FRAMEBUFFER, mirrorKeys.fbo);
        glViewport(0, 0, mirrorKeys.w, mirrorKeys.h);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glFrontFace(GL_CW);
        keyboard(1);
        glFrontFace(GL_CCW);
        glBindTexture(GL_TEXTURE_2D, mirrorKeys.tex);
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    // The panel, the keyboard, the hands of flesh.
    if (whole && samples > 1) { // each point of a pixel for itself
        glEnable(GL_SAMPLE_SHADING);
        glMinSampleShading(1.0f);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    glViewport(0, 0, w, h);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (camera.placed) { // a real one is there: only the notes' light on its keys, added to it
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glFrontFace(camera.mirrored ? GL_CW : GL_CCW);
    }
    keyboard(0);
    glDisable(GL_BLEND);
    if (!look.transparent) {
        glDisable(GL_CULL_FACE);
        const GLuint p = window ? pWindow : behind == (int) Mood::tiles ? pLanes : pPanel;
        use(p);
        if (window) {
            image(p, "placePicture", 5, place.tex);
            const Mood there = behind < kMoods ? (Mood) behind : mood; // (what one brings is bent as its mood's own would be)
            glUniform1f(glGetUniformLocation(p, "bends"), there == Mood::tide ? 0.25f : there == Mood::aura ? 1.3f : drawn(there) ? 0.6f : 1.0f);
            glUniform1f(glGetUniformLocation(p, "dims"), behind >= kMoods ? 0.6f : there == Mood::fire ? 0.92f : there == Mood::tide || there == Mood::water ? 0.25f : drawn(there) ? 0.45f : 0.72f);
            const pf::StageMood& to = look.tuned.to;
            const bool graded = to.placeLight != 100.0f || to.placeColour != 100.0f || to.placeHue != 0.0f;
            glUniform4f(glGetUniformLocation(p, "grade"), to.placeLight / 100.0f, to.placeColour / 100.0f, to.placeHue * 0.01745329f, !graded ? 0.0f : to.place == pf::StageMood::kPicture || to.place == pf::StageMood::kVideo ? 2.0f : 1.0f);
            glUniform1f(glGetUniformLocation(p, "blur"), 0.0004f * std::clamp(to.placeBlur, 0.0f, 100.0f));
            image(p, "placeSoft", 6, placeSoft.tex);
        }
        image(p, "notesPicture", 0, flat.tex);
        image(p, "keysMirrored", 1, mirrorKeys.tex);
        image(p, "air", 3, air[0]);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glEnable(GL_CULL_FACE);
    }
    if (skinned)
        flesh(f, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, opaque.fbo);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    // The glass, then the sparks. (Over a real piano their plane may lean: drawn upright, by a camera that leans.)
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    if (camera.placed && camera.tilt != 0.0f) {
        const Camera l = leaning(camera);
        const auto lp = l.viewProjection(jx, jy, 0, 0);
        std::copy(lp.begin(), lp.end(), b.viewProjection);
        b.eye[0] = l.eye.x;
        b.eye[1] = l.eye.y;
        b.eye[2] = l.eye.z;
        glBindBuffer(GL_UNIFORM_BUFFER, frameBlock);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof b, &b);
    }
    if (!f.waves.empty()) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(0);
        glDisable(GL_CULL_FACE);
        use(pWaves);
        image(pWaves, "air", 0, air[0]);
        image(pWaves, "airLit", 1, air[1]);
        image(pWaves, "cloud", 2, cloud, GL_TEXTURE_3D);
        // Over a place that is bright of itself (lava, a lit street, the evening sky): each as measured on two strikes that meet.
        constexpr float kOver[kMoods] = { 1.0f, 1.4f, 2.5f, 1.6f, 1.25f, 2.2f, 1.6f, 1.6f, 2.2f, 2.0f, 1.8f, 2.0f, 1.4f, 1.3f, 2.2f, 1.6f, 1.5f, 1.0f };
        glUniform1f(glGetUniformLocation(pWaves, "over"), look.transparent ? 1.0f : behind >= kMoods ? 1.7f : kOver[(std::size_t) behind]);
        constexpr float kTorn = 1.4f; // (by how much what they are made of is blown about: waves.frag.glsl)
        glUniform4f(glGetUniformLocation(pWaves, "reach"), std::max(camera.left, airReach[0] - kTorn), std::min(camera.right_, airReach[1] + kTorn), airReach[2], std::min(kAirHigh, airReach[3] + kTorn));
        glBindVertexArray(emptyVao);
        glDisable(GL_SAMPLE_SHADING); // (soft, and its lines smooth of themselves: once a pixel is enough)
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (whole && samples > 1)
            glEnable(GL_SAMPLE_SHADING);
        glEnable(GL_CULL_FACE);
        glDepthMask(1);
        glDisable(GL_BLEND);
    }
    if (!f.notes.empty()) {
        const bool living = !sober(mood);
        const GLuint p = drawn(mood) ? pDrawn : living ? pLiving : mood == Mood::tiles ? pTile : pNote;
        use(p);
        if (living) {
            image(p, "cloud", 0, cloud, GL_TEXTURE_3D);
            image(p, "air", 2, air[0]);
            image(p, "airLit", 3, air[1]);
        } else
            image(p, "notesPicture", 0, flat.tex);
        image(p, "behind", 1, opaque.tex);
        glUniform1i(glGetUniformLocation(p, "mirror"), 0);
        glUniform1i(glGetUniformLocation(p, "keys"), living ? 2 : 0);
        if (living || look.transparent) {
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
        glDepthMask(living ? 0 : 1); // (their airs overlap)
        boxes(f.notes, false);
        glDepthMask(1);
        glFrontFace(GL_CCW);
    }
    if (!f.sprites.empty()) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // (lights: an alpha of 0, added)
        glDepthMask(0);
        glDisable(GL_CULL_FACE);
        use(pSprite);
        image(pSprite, "notesPicture", 0, flat.tex);
        image(pSprite, "cloud", 1, cloud, GL_TEXTURE_3D);
        image(pSprite, "air", 2, air[0]);
        glBindVertexArray(spriteVao);
        glBindBuffer(GL_ARRAY_BUFFER, spriteBuffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (f.sprites.size() * sizeof(Sprite)), f.sprites.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei) f.sprites.size());
        glDepthMask(1);
    }
    glDisable(GL_SAMPLE_SHADING);
    if (handsThere && !skinned) { // of glass: over all of it, which they bend: the farther one first
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, opaque.fbo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        use(pHand);
        image(pHand, "behind", 0, opaque.tex);
        image(pHand, "notesPicture", 1, flat.tex);
        image(pHand, "cloud", 2, cloud, GL_TEXTURE_3D);
        glUniform1f(glGetUniformLocation(pHand, "solid"), std::clamp(look.hands / 100.0f, 0.0f, 1.0f));
        glBindVertexArray(meshVao);
        for (int i = 0; i < 2; ++i) { // (crossed, the right one is above)
            const HandShape& s = f.hands[(std::size_t) i];
            if (s.colour[3] <= 0.0f)
                continue;
            float low[3] { 1e9f, 1e9f, 1e9f }, high[3] { -1e9f, -1e9f, -1e9f };
            const auto take = [&](const HandShape::Point& p) {
                for (std::size_t c = 0; c < 3; ++c) {
                    low[c] = std::min(low[c], p[c] - p[3] - 0.5f);
                    high[c] = std::max(high[c], p[c] + p[3] + 0.5f);
                }
            };
            for (const auto& finger : s.fingers)
                for (const auto& p : finger)
                    take(p);
            for (const auto& p : s.palm)
                take(p);
            for (const auto& p : s.arm)
                take(p);
            glUniform4f(glGetUniformLocation(pHand, "low"), low[0], low[1], low[2], 0);
            glUniform4f(glGetUniformLocation(pHand, "high"), high[0], high[1], high[2], 0);
            glUniform1i(glGetUniformLocation(pHand, "which"), i);
            glDrawElementsInstanced(GL_TRIANGLES, meshCount, GL_UNSIGNED_SHORT, nullptr, 1);
        }
    }
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    if (kWeb) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, opaque.fbo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
    use(pResolve);
    if (kWeb)
        image(pResolve, "samples", 0, opaque.tex);
    else
        image(pResolve, "samples", 0, msColour, GL_TEXTURE_2D_MULTISAMPLE);
    glUniform1i(glGetUniformLocation(pResolve, "count"), samples);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Renderer::draw(const std::function<void(Frame&, double, const Look&)>& build, double now, const Look& look, const Camera& camera, const Quality& quality,
                    const Look* former, float progress)
{
    const bool turning = progress < 1.0f && former != nullptr;
    const Look& old = turning ? *former : look;
    glBeginQuery(GL_TIME_ELAPSED, queries[queryAt & 3u]);
    const int n = std::max(1, quality.samples);
    GLuint result = turning ? turned.tex : picture.tex;
    for (int i = 0; i < n; ++i) {
        const float u = n > 1 ? spread(i + 1, 2) - 0.5f : 0.0f, v = n > 1 ? spread(i + 1, 3) - 0.5f : 0.0f;
        const float turn = 6.2831853f * spread(i + 1, 5), radius = quality.aperture * std::sqrt(spread(i + 1, 7));
        const double at = now + quality.shutter * (n > 1 ? ((double) i + 0.5) / n - 0.5 : 0.0);
        if (turning) {
            build(frame, at, old);
            scene(frame, at, old, camera, 2.0f * u / (float) w, 2.0f * v / (float) h, n > 1 ? radius * std::cos(turn) : 0.0f, n > 1 ? radius * std::sin(turn) : 0.0f);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, picture.fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, before.fbo);
            glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        if (turning || i == 0 || quality.shutter > 0.0)
            build(frame, at, look);
        scene(frame, at, look, camera, 2.0f * u / (float) w, 2.0f * v / (float) h, n > 1 ? radius * std::cos(turn) : 0.0f, n > 1 ? radius * std::sin(turn) : 0.0f);
        if (turning) {
            glBindFramebuffer(GL_FRAMEBUFFER, turned.fbo);
            use(pTurn);
            image(pTurn, "before", 0, before.tex);
            image(pTurn, "after", 1, picture.tex);
            image(pTurn, "cloud", 2, cloud, GL_TEXTURE_3D);
            glUniform4f(glGetUniformLocation(pTurn, "turned"), progress, 0, 0, 0);
            glBindVertexArray(emptyVao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        if (n > 1) {
            glBindFramebuffer(GL_FRAMEBUFFER, sum.fbo);
            if (i == 0) {
                glClearColor(0, 0, 0, 0);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
            use(pUp); // (its tent on a step of nothing: a copy, times 1 / n)
            image(pUp, "image", 0, turning ? turned.tex : picture.tex);
            glUniform4f(glGetUniformLocation(pUp, "texel"), 0, 0, 1.0f / (float) n, 0);
            glBindVertexArray(emptyVao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glDisable(GL_BLEND);
            result = sum.tex;
        }
    }

    // The bloom, down then up.
    glBindVertexArray(emptyVao);
    use(pDown);
    GLuint source = result;
    int fw = w, fh = h;
    for (std::size_t i = 0; i < bloom.size(); ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloom[i].fbo);
        glViewport(0, 0, bloom[i].w, bloom[i].h);
        image(pDown, "image", 0, source);
        glUniform4f(glGetUniformLocation(pDown, "texel"), 1.0f / (float) fw, 1.0f / (float) fh, i == 0 ? 1.0f : 0.0f, 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        source = bloom[i].tex;
        fw = bloom[i].w;
        fh = bloom[i].h;
    }
    use(pUp);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    for (std::size_t i = bloom.size(); i-- > 1;) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloom[i - 1].fbo);
        glViewport(0, 0, bloom[i - 1].w, bloom[i - 1].h);
        image(pUp, "image", 0, bloom[i].tex);
        glUniform4f(glGetUniformLocation(pUp, "texel"), 1.0f / (float) bloom[i].w, 1.0f / (float) bloom[i].h, 0.85f, 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, output.fbo);
    glViewport(0, 0, w, h);
    use(pFinal);
    image(pFinal, "image", 0, result);
    image(pFinal, "bloom", 1, bloom.empty() ? result : bloom[0].tex);
    glUniform4f(glGetUniformLocation(pFinal, "grade"), 0.13f * look.bloom / 40.0f, 0, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEndQuery(GL_TIME_ELAPSED);
    if (++queryAt >= 4) { // the oldest of the ring: done long ago
        GLuint64 ns = 0;
        glGetQueryObjectui64v(queries[queryAt & 3u], GL_QUERY_RESULT, &ns);
        lastMs = (double) ns / 1e6;
    }
}

void Renderer::request()
{
    Pending& p = pending[asked % pending.size()];
    if (p.fence != nullptr) { // never taken: dropped
        glDeleteSync(p.fence);
        p.fence = nullptr;
        had = std::max(had, asked - pending.size() + 1);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, output.fbo);
    // (BGRA: the cards' own order, OBS's and JUCE's)
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, p.buffer);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    p.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    ++asked;
}

bool Renderer::fetch(std::uint8_t* pixels, bool finish)
{
    if (had == asked)
        return false;
    Pending& p = pending[had % pending.size()];
    const GLenum state = glClientWaitSync(p.fence, GL_SYNC_FLUSH_COMMANDS_BIT, finish ? 2'000'000'000ull : 0ull);
    if (state == GL_TIMEOUT_EXPIRED)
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
