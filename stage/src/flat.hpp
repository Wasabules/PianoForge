// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "gl.hpp"

#include <keyboard_picture.hpp> // obs/src: what is drawn, and where

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pf::stage {

/// The flat keyboard (the "PianoForge keyboard" source of the OBS plugin) drawn without OBS, on the current OpenGL context: the same
/// picture (KeyboardPicture), by the same shader, whose text is OBS's own (obs/data/pianoforge-keyboard.effect) put into OpenGL's
/// words here.
class FlatDrawing {
public:
    FlatDrawing() = default;
    ~FlatDrawing();
    FlatDrawing(const FlatDrawing&) = delete;
    FlatDrawing& operator=(const FlatDrawing&) = delete;

    bool start(std::string& error);
    bool resize(int width, int height, std::string& error);
    /// The picture as it is now; over a dark ground, or, `transparent`, over nothing (premultiplied).
    void draw(pfobs::KeyboardPicture& picture, const pfobs::KeyboardSettings& look, double seconds, bool transparent);
    /// Its bytes, BGRA, the top row first: asked for, then had (as Renderer's).
    void request();
    bool fetch(std::uint8_t* pixels, bool finish);
    int width() const noexcept { return w; }
    int height() const noexcept { return h; }

private:
    class Paper;
    struct Target { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
    struct Pending { GLuint buffer = 0; GLsync fence = nullptr; };
    struct Program {
        GLuint id = 0;
        GLint place = -1, whole = -1;
        std::array<GLint, (std::size_t) pfobs::Param::count> params {};
    };
    Program program(const char* pixelShader, std::string& error);
    GLuint link(const char* vertex, const std::string& fragment, std::string& error);
    bool target(Target& t, int width, int height, std::string& error);
    void drop(Target& t);
    void pass(const Program& p, const Target& to, const Target& from, float stepX, float stepY);

    std::array<Program, (std::size_t) pfobs::Shape::count> shapes {};
    Program image, bright, blur, bloom, ground;
    GLuint empty = 0, sparksVao = 0, sparksBuffer = 0;
    std::array<GLuint, 3> linePoints {};
    std::size_t nextLine = 0;
    Target board, glowA, glowB, output;
    std::array<Pending, 3> pending {};
    std::uint64_t asked = 0, had = 0;
    int w = 0, h = 0;
};

} // namespace pf::stage
