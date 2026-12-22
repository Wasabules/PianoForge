// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// What the 3D piano's source does with the camera that films a real piano, beside showing it: where the hands are (on the
// graphics card, within the frame: the light goes behind them with no lateness), and small grey pictures for who looks for
// the keyboard or measures the camera's lateness (piano_eye.hpp).

#include "piano_eye.hpp"

#include <obs-module.h>

#include <cstdint>

namespace pfobs {

class CameraWork {
public:
    static constexpr std::uint32_t kWide = 960; // the pictures worked on, at most

    /// All in the graphics thread, within OBS's graphics context.
    void destroy();
    /// Once a frame, before anything is drawn: the camera's picture, and where the hands are in it (`hands`).
    void look(obs_source_t* camera, std::uint32_t width, std::uint32_t height, bool hands);
    /// The camera's picture of now is the piano without hands.
    void takeReference() { taken = false; }
    /// Draws a premultiplied picture over what is there, stopped by the hands (0 to 1); false: not now, draw it plainly.
    bool drawBehindHands(gs_texture_t* picture, std::uint32_t width, std::uint32_t height, float stopped);

    /// Asks for a grey copy of the picture of this frame; it is there a frame later, `ns` the time it was shown at.
    void askGrey(std::uint64_t ns);
    bool grey(Grey& out, std::uint64_t& ns);

private:
    bool ready(std::uint32_t width, std::uint32_t height);
    bool pass(gs_texrender_t* to, std::uint32_t w, std::uint32_t h, const char* technique, gs_texture_t* picture, float stepX = 0.0f, float stepY = 0.0f, float amount = 0.0f);

    gs_effect_t* effect = nullptr;
    bool broken = false, taken = false, masked = false, copied = false, lookedAt = false;
    gs_texrender_t* camera[2] {};  // now and the frame before
    gs_texrender_t* learnt[2] {};  // the piano alone, now and before
    gs_texrender_t *gain = nullptr, *rough = nullptr, *mask[2] {};
    int now = 0, known = 0;
    gs_stagesurf_t* stage = nullptr;
    std::uint32_t w = 0, h = 0;
    std::uint64_t copiedNs = 0;
};

} // namespace pfobs
