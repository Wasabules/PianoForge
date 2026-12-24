// SPDX-License-Identifier: AGPL-3.0-or-later
#include "key_travel.hpp"

namespace pf::stage {

namespace {
constexpr double kOne = 0.025;     // two voices, or two hands, that strike a key within that time strike it once
constexpr float kRise = 0.090f;    // seconds to come up, let go with nothing after
constexpr float kLiveRise = 0.055f; // the same live, where it was half up when that was told
constexpr float kSeenUp = 0.050f;  // by then, live, it is seen to be up,
constexpr float kLater = 0.038f;   // and after a strike it goes on no longer than that

float leadOf(float strength) noexcept { return pressedFor(strength) + 0.002f; }
float spanOf(float strength) noexcept { return 0.074f - 0.042f * std::sqrt(strength); }

/// Let go, it springs up, and slows down as it comes to the top (1).
float risen(float t) noexcept { t = 1.0f - std::clamp(t, 0.0f, 1.0f); return 1.0f - t * t; }

/// Thrown against its felt, what comes back of it: once, then a little (1 at the most).
float bounce(float t, float time) noexcept
{
    const auto arc = [](float x) { return x > 0.0f && x < 1.0f ? 4.0f * x * (1.0f - x) : 0.0f; };
    return arc(t / time) + 0.25f * arc((t - time) / (0.6f * time));
}
// How far it bounces, the hardest struck: a sixth of its way at the bottom, a fifth at the top. That is chosen by eye, and is more
// than felt gives back: a true bounce would be less than a pixel. As the square of the strike: played softly, not at all.
constexpr float kAtBottom = 0.16f, kAtTop = 0.20f, kBounce = 0.050f;
} // namespace

void KeyTravel::add(double start, double end, float strength) noexcept
{
    if (start > now + kAhead * rate)
        return;
    Stroke next { start, end, strength };
    if (any) {
        const double between = start - last.start;
        const bool held = last.end < last.start;
        if (between < kOne * rate) {
            last.strength = std::max(last.strength, strength);
            last.end = held || end < start ? last.start - 1.0 : std::max(last.end, end);
            return;
        }
        double let = held ? start : std::min(last.end, start);
        if (known) {
            let = std::max(std::min(let, start - letGoBefore(between)), last.start + heldAtLeast(between));
            if (held || (end >= start && last.end > end)) // a voice holds it on, that another one struck again
                next.end = held ? start - 1.0 : last.end;
        }
        next.up = (float) ((start - let) / rate);
        next.since = (float) (between / rate);
        most = std::max(most, of(last, let, &next));
    }
    last = next;
    any = true;
}

float KeyTravel::down() const noexcept
{
    return any ? std::max(most, of(last, last.end < last.start ? now + 1000.0 * rate : last.end, nullptr)) : 0.0f;
}

float KeyTravel::of(const Stroke& s, double end, const Stroke* next) const noexcept
{
    const auto age = (float) ((now - s.start) / rate), over = (float) ((now - end) / rate);

    // Down.
    float fall, bottom; // how far, and at what age it is there
    if (known) { // in half of the time it was up, if that is less than it would take
        const float quick = std::clamp(0.5f * s.up / leadOf(s.strength), 0.3f, 1.0f);
        fall = keyDown(age / quick, s.strength);
        bottom = quick * (spanOf(s.strength) - leadOf(s.strength));
    } else { // from where it was as it was struck, or a little later
        if (age < -s.up)
            return 0.0f;
        const float later = std::min({ std::max(0.0f, kSeenUp - s.up), kLater, 0.38f * s.since }), lack = later / kLater;
        const float force = std::max(s.strength, 0.5f * lack), from = 1.0f - risen((s.up + later) / kLiveRise);
        const float shift = later + lack * leadOf(force);
        fall = from + (1.0f - from) * keyDown(age - shift, force);
        bottom = shift + spanOf(force) - leadOf(force);
    }
    const float frank = s.strength * s.strength;
    float at = fall - kAtBottom * frank * bounce(age - bottom, kBounce);

    // Up.
    if (over > 0.0f) {
        float time = known ? kRise : kLiveRise;
        if (known && next != nullptr)
            time = std::clamp(0.9f * (next->up - std::min(leadOf(next->strength), 0.5f * next->up)), 0.025f, kRise);
        at = std::min(at, 1.0f - risen(over / time));
        // (thrown up by a short frank stroke, more than by a finger that leaves a key it has held)
        const float held = std::max(0.0f, (float) ((end - s.start) / rate));
        if (next == nullptr || next->up > time + kBounce + leadOf(next->strength))
            at = std::max(at, kAtTop * frank * (0.3f + 0.7f * std::exp(-held / 0.30f)) * bounce(over - time, kBounce));
    }
    return at;
}

} // namespace pf::stage
