// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// What the plugin understands of a camera's picture of a piano, without OBS: where the keyboard is in it, and how late
// the picture is on the sound.

#include <pianoforge/piano_placement.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace pfobs {

/// A picture in greys, 0 to 1, row by row from the top.
struct Grey {
    int width = 0, height = 0;
    std::vector<float> v;
    /// Between the pixels; outside the picture, -1.
    float at(float x, float y) const noexcept
    {
        if (!(x >= 0.0f && y >= 0.0f && x <= (float) (width - 1) && y <= (float) (height - 1)))
            return -1.0f;
        const int x0 = x < (float) (width - 1) ? (int) x : width - 2, y0 = y < (float) (height - 1) ? (int) y : height - 2;
        const float fx = x - (float) x0, fy = y - (float) y0;
        const float* p = v.data() + (std::size_t) y0 * (std::size_t) width + (std::size_t) x0;
        return (p[0] * (1.0f - fx) + p[1] * fx) * (1.0f - fy) + (p[width] * (1.0f - fx) + p[width + 1] * fx) * fy;
    }
};

/// Finds a piano's keyboard in a picture, its keys from `first` to `last` all in view: fills the placement's corners
/// and returns how well a keyboard drawn there matches what is seen (0 to 1; under kFound, none was found, and the
/// corners are left alone). A line across black keys goes dark and light in twos and threes as nothing else does: the
/// lines of the picture that do so give the keys' names and places along them; the rest (how deep the keys go, which
/// way they lean) is searched by laying a drawn keyboard over the picture, then refined to a fraction of a pixel.
/// Hands over some of the keys do no harm. About a second for a picture 960 wide: not for a thread that draws.
inline constexpr float kFound = 0.55f;
float findPiano(const Grey& picture, int first, int last, pf::PianoPlacement& placement);

/// How well a keyboard at these corners matches the picture, as above.
float matchPiano(const Grey& picture, const pf::PianoPlacement& placement);

/// What moves at each key between two pictures (the mean change of its grey, 21 to 108), the keyboard being there.
std::array<float, 88> motionByKey(const Grey& before, const Grey& now, const pf::PianoPlacement& placement);

/// How late a camera is on the sound: a key struck is seen to move so long after its note is heard. Each picture's
/// motions and each note are given with their times (seconds, one clock: when the picture was shown, when the note was
/// heard); the lateness is the one at which the keys that were struck are those that moved.
class LagMeter {
public:
    static constexpr double kMost = 0.8;                 // the most late a camera may be
    static constexpr int kNotes = 14;                    // struck, before an answer is worth giving
    void picture(double seconds, const std::array<float, 88>& motion);
    void note(double seconds, int key);
    int notes() const noexcept { return (int) struck.size(); }
    /// The lateness in seconds, and how much the motion then stands out of the rest (`clear`: over 3 is sure). False
    /// when too little was played.
    bool answer(double& late, double& clear) const;
    void reset() { *this = {}; }

private:
    struct Seen {
        double t;
        std::array<float, 88> motion;
    };
    struct Struck {
        double t;
        int key;
    };
    std::vector<Seen> seen;
    std::vector<Struck> struck;
};

} // namespace pfobs
