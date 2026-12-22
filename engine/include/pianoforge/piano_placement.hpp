// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace pf {

/// Where a real piano is in a camera's picture, for the stage (stage/) to draw its notes as if they fell on it: the
/// four corners of its keys, as someone points at them, 0 to 1 across the picture and down it. What a camera does to a
/// flat thing it does to any picture of it (a homography), so four points say everything about the keys' own plane;
/// with the size of a real keyboard, they say where the camera is too (stage/src/scene.cpp).
struct PianoPlacement {
    enum Corner { backLeft, backRight, frontRight, frontLeft }; // back: where the keys go under the lid; left: the bass
    std::array<float, 8> corners { 0.10f, 0.62f, 0.90f, 0.62f, 0.95f, 0.85f, 0.05f, 0.85f }; // x, y of each
    float firstKey = 21, lastKey = 108; // the real piano's, MIDI
    float tilt = 0;                     // degrees: the notes' plane upright (0), or leaning away toward flat (90)
    float height = 0;                   // how high the notes appear, in white keys; 0: from the top of the picture
    bool operator==(const PianoPlacement&) const = default;
};

/// The map of the keys' plane to the picture, row by row: a point (s, t) of the keys, 0 to 1 from the bass to the
/// treble and from the back to the front, is seen at ((m0 s + m1 t + m2) / w, (m3 s + m4 t + m5) / w), w = m6 s + m7 t + 1.
/// False when the corners make no keyboard: three in a line, or the shape crossed or folded.
inline bool placementMap(const PianoPlacement& p, std::array<double, 9>& m) noexcept
{
    double x[4], y[4];
    for (std::size_t i = 0; i < 4; ++i) {
        x[i] = (double) p.corners[2 * i];
        y[i] = (double) p.corners[2 * i + 1];
        if (!std::isfinite(x[i]) || !std::isfinite(y[i]))
            return false;
    }
    double sign = 0.0;
    for (std::size_t i = 0; i < 4; ++i) { // all the turns the same way
        const std::size_t j = (i + 1) & 3u, k = (i + 2) & 3u;
        const double turn = (x[j] - x[i]) * (y[k] - y[j]) - (y[j] - y[i]) * (x[k] - x[j]);
        if (std::fabs(turn) < 1e-5 || turn * sign < 0.0)
            return false;
        sign = turn;
    }
    // The unit square to a quadrilateral (Heckbert, "Fundamentals of texture mapping", 1989).
    const double dx1 = x[1] - x[2], dx2 = x[3] - x[2], dx3 = x[0] - x[1] + x[2] - x[3];
    const double dy1 = y[1] - y[2], dy2 = y[3] - y[2], dy3 = y[0] - y[1] + y[2] - y[3];
    const double d = dx1 * dy2 - dx2 * dy1, g = (dx3 * dy2 - dx2 * dy3) / d, h = (dx1 * dy3 - dx3 * dy1) / d;
    m = { x[1] - x[0] + g * x[1], x[3] - x[0] + h * x[3], x[0], y[1] - y[0] + g * y[1], y[3] - y[0] + h * y[3], y[0], g, h, 1.0 };
    return true;
}

/// A point of the keys (as above) in the picture.
inline std::array<float, 2> placed(const std::array<double, 9>& m, double s, double t) noexcept
{
    const double w = m[6] * s + m[7] * t + m[8];
    return { (float) ((m[0] * s + m[1] * t + m[2]) / w), (float) ((m[3] * s + m[4] * t + m[5]) / w) };
}

} // namespace pf
