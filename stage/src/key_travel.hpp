// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace pf::stage {

// How a key moves. Struck, it goes down as the hammer leaves, the quicker the harder; let go, it comes up; struck again, it has
// come up in between, or there would be no second note: a grand's key by a third of its way at the least, an upright's by nearly
// all of it (Askenfelt and Jansson, "From touch to string vibrations", in "Five lectures on the acoustics of the piano", KTH
// 1990). Struck frankly it does not stop dead either, at the bottom on its felt nor back at the top. The key that is drawn
// (scene.cpp) and the finger on it (hand_gesture.cpp) both ask here.

/// How long before its hammer strikes a key begins to go down: some 20 ms struck hard, more than twice that pressed softly.
inline float pressedFor(float strength) noexcept { return 0.054f - 0.034f * std::sqrt(strength); }
/// A key under a finger, `age` seconds after its hammer struck (below 0: before), 0 up, 1 down.
inline float keyDown(float age, float strength) noexcept
{
    const float t = std::clamp((age + pressedFor(strength) + 0.002f) / (0.074f - 0.042f * std::sqrt(strength)), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// How long before the same key is struck again it is let go, `between` seconds after it was first struck: nearly half of that
/// time, at most a quarter of a second; and quick repetitions, ten a second, leave it more than half, to come up and go down.
inline double letGoBefore(double between) noexcept { return std::clamp(0.45 * between, std::min(0.075, 0.62 * between), 0.24); }
/// And how long it is held at the least.
inline double heldAtLeast(double between) noexcept { return std::min(0.05, 0.38 * between); }

/// One key at an instant, from the strikes around it, given in the order they come (seconds of the notes, which go by `rate` as
/// fast as time). A function of the instant and of the strikes alone, as all of the scene.
///
/// Known in advance, music lets a key go in time for its next strike, whatever its notes say (many files hold a repeated note
/// until the very instant it is struck again). Played live, a strike is known once it is there, and a keyboard tells that a key
/// is let go when it is half up already: often 20 or 30 ms before the next strike, a picture or two. So the key comes up the
/// faster, and if there was no time to see it, it goes on for a moment after the strike, 38 ms at the most, then falls.
class KeyTravel {
public:
    KeyTravel() = default;
    KeyTravel(double at, double notesRate, bool isKnown) noexcept : now(at), rate(notesRate), known(isKnown) {}
    /// How far ahead of the instant a strike counts (seconds).
    static constexpr double kAhead = 0.30;
    /// `end` before `start`: held still.
    void add(double start, double end, float strength) noexcept;
    /// How far down it is: 0 up, 1 at the bottom.
    float down() const noexcept;

private:
    struct Stroke {
        double start = 0.0, end = 0.0;
        float strength = 0.0f;
        float up = 1e3f, since = 1e3f; // real seconds since it was last let go, and struck, when it is
    };
    float of(const Stroke& s, double end, const Stroke* next) const noexcept;

    double now = 0.0, rate = 1.0;
    bool known = true, any = false;
    Stroke last;
    float most = 0.0f;
};

} // namespace pf::stage
