// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace pf::stage {

/// How hard it is being played at the layers' instant: the force of the strikes of the last seconds, each forgotten in
/// about two. A quiet piece stays around 0.5, a full one between 2 and 4, chords hammered out go past 6.
inline float driveOf(const std::vector<Layer>& layers)
{
    constexpr double kForget = 1.8;
    double sum = 0.0;
    for (const Layer& layer : layers) {
        if (layer.notes == nullptr || layer.motion == Motion::keysMove) // (those are heard in another layer)
            continue;
        const double rate = std::max(0.05, layer.rate);
        for (const Note& n : layer.notes->notes()) {
            if (n.start > layer.now)
                break;
            const double age = (layer.now - n.start) / rate;
            if (age < 6.0 * kForget)
                sum += std::pow(n.velocity / 127.0, 1.6) * std::exp(-age / kForget) / kForget;
        }
    }
    return (float) sum;
}

/// Which mood is shown, and the way from one to the next: the new one rises from the keys, over the old one, in a
/// second and a half. Another mood may take over by itself while it is played hard: it comes as soon as the playing
/// has been hard for a moment, and leaves once it has been calm for a few seconds, so that one loud chord, or one
/// breath in a loud passage, changes nothing.
class MoodTurn {
public:
    static constexpr double kSeconds = 1.5, kHardFor = 0.6, kCalmFor = 5.0;

    /// The mood to show at an instant (`clock`, seconds, going forward). `ready`: whether one can be drawn already; until it
    /// can, the one that is there stays.
    void follow(const pf::StageLook& look, float drive, double clock, const std::function<bool(Mood)>& ready = {})
    {
        Look l;
        static_cast<pf::StageLook&>(l) = look;
        Mood wanted = moodOf(l);
        if (look.moodLoud >= -0.5f) {
            const float hard = 0.8f * std::pow(9.0f, std::clamp(look.moodForce, 0.0f, 100.0f) / 100.0f); // 0.8 to 7.2, 2.4 in the middle
            if (drive > (loud ? 0.55f * hard : hard)) {
                if (since < 0.0)
                    since = clock;
                last = clock;
                loud = loud || clock - since >= kHardFor;
            } else {
                since = -1.0;
                loud = loud && clock - last < kCalmFor;
            }
            if (loud) {
                l.mood = look.moodLoud;
                wanted = moodOf(l);
            }
        } else
            loud = false;
        if (!begun) {
            begun = true;
            now = before = wanted;
            start = clock - kSeconds;
        }
        if (clock < start) // the clock began again
            start = clock - kSeconds;
        waiting = wanted != now && clock - start >= kSeconds && ready && !ready(wanted);
        if (wanted != now && clock - start >= kSeconds && !waiting) { // one change at a time
            before = now;
            now = wanted;
            start = clock;
        }
        at = (float) std::clamp((clock - start) / kSeconds, 0.0, 1.0);
    }
    Mood mood() const noexcept { return now; }
    Mood from() const noexcept { return before; }
    /// Whether another mood is wanted that cannot be drawn yet.
    bool waits() const noexcept { return waiting; }
    float progress() const noexcept { return now == before ? 1.0f : at; } // 1: there
    bool isLoud() const noexcept { return loud; }

private:
    Mood now = Mood::glass, before = Mood::glass;
    double start = 0.0, since = -1.0, last = 0.0;
    float at = 1.0f;
    bool begun = false, loud = false, waiting = false;
};

} // namespace pf::stage
