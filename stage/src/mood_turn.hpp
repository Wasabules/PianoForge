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

/// A mood as it is shown: which, how it is tuned, and by how much its own clocks are off (Look::airLag, placeLag).
struct Worn {
    Mood mood = Mood::glass;
    pf::StageMoodTuned tuned;
    double airLag = 0.0, placeLag = 0.0;
    /// Two that are made from the same one are two; one that is being tuned stays itself.
    bool same(const Worn& o) const noexcept { return mood == o.mood && tuned.id == o.tuned.id; }
};

/// A look with a mood on, and what that mood says of the lights, the colours and the lamps. The numbers of what flies, of the waves
/// and of the place are left to who draws them (Look::tuned).
inline Look wearing(const pf::StageLook& look, const Worn& worn)
{
    Look l;
    static_cast<pf::StageLook&>(l) = look;
    l.mood = (float) (int) worn.mood;
    l.tuned = worn.tuned;
    l.airLag = worn.airLag;
    l.placeLag = worn.placeLag;
    const pf::StageMood& to = worn.tuned.to;
    l.light *= to.light / 100.0f;
    l.bloom *= to.bloom / 100.0f;
    l.reflection *= to.mirror / 100.0f;
    if (to.colours > 0.5f) {
        l.colourMode = 2.0f;
        l.hueLeft = to.hueLeft;
        l.hueRight = to.hueRight;
        l.saturation = to.saturation;
    }
    if (to.lamp.own > 0.5f && l.lamp.own < 0.5f) // (one light chosen for them all goes before)
        l.lamp = to.lamp;
    return l;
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
    void follow(const pf::StageLook& look, float drive, double clock, const std::function<bool(const Worn&)>& ready = {})
    {
        Look l;
        static_cast<pf::StageLook&>(l) = look;
        Worn wanted { moodOf(l), look.tuned };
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
                wanted = { moodOf(l), look.tunedLoud };
            }
        } else
            loud = false;
        if (!begun) {
            begun = true;
            shown = former = wanted;
            start = clock - kSeconds;
        }
        const bool other = !wanted.same(shown);
        if (!other) { // tuned while it is there: at once; the clocks go on from where they are, faster or slower
            const pf::StageMood &was = shown.tuned.to, &is = wanted.tuned.to;
            shown.airLag += clock * (double) (was.airPace - is.airPace) / 100.0;
            shown.placeLag += clock * (double) (was.placePace - is.placePace) / 100.0;
            shown.tuned = wanted.tuned;
        }
        if (clock < start) // the clock began again
            start = clock - kSeconds;
        waiting = other && clock - start >= kSeconds && ready && !ready(wanted);
        if (other && clock - start >= kSeconds && !waiting) { // one change at a time
            former = shown;
            shown = wanted;
            start = clock;
        }
        at = (float) std::clamp((clock - start) / kSeconds, 0.0, 1.0);
    }
    const Worn& now() const noexcept { return shown; }
    const Worn& before() const noexcept { return former; }
    Mood mood() const noexcept { return shown.mood; }
    Mood from() const noexcept { return former.mood; }
    /// Whether another mood is wanted that cannot be drawn yet.
    bool waits() const noexcept { return waiting; }
    float progress() const noexcept { return shown.same(former) ? 1.0f : at; } // 1: there
    bool isLoud() const noexcept { return loud; }

private:
    Worn shown, former;
    double start = 0.0, since = -1.0, last = 0.0;
    float at = 1.0f;
    bool begun = false, loud = false, waiting = false;
};

} // namespace pf::stage
