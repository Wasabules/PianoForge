// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "scene.hpp"

#include <cstdint>

namespace pf::stage {

/// What a note throws into the air, in the living moods: as it falls, when it strikes, while it sounds. Laws of time
/// again: the same drop at the same instant, whenever it is drawn.
struct Strike {
    float x = 0, y0 = 0, y1 = 0; // its place, its two ends now
    float speed = 0;             // it goes down (falling) or up (rising), keys a second
    float age = 0, over = 0, length = 0, strength = 0; // seconds since its strike (negative: to come), since its end
    bool black = false, falling = true, bar = true;    // bar: it is seen as a note, not only as a key
    Vec3 colour;
    std::uint32_t seed = 0;
    float chord = 0;             // the force of all that was struck with it, itself in
    bool lowest = true;          // of those, the one that speaks for them all
};
void throwUp(Frame& out, Mood mood, const Strike& s, float power, float amount, const Camera& camera);
/// A strike's wave in the mood's air, `hard` as it strikes (a chord's notes the harder for each other).
void sendWave(Frame& out, Mood mood, const Strike& s, float hard);
/// What leaps up between two keys, at the instant and the place where the waves of their strikes run into each other.
void meetings(Frame& out, Mood mood, float power, float amount);
/// How high over its key a strike's own firework opens, and how long after it (Festival).
inline float burstHeight(const Strike& s, float hard) noexcept { return 2.2f + 3.4f * s.strength * hard; }
inline constexpr float kBurstLate = 0.16f;
/// The strongest waves, at most kMaxWaves (the first left out takes its strength from them all, so that none goes at once),
/// from left to right, and which others each has met head on.
void settle(std::vector<Wave>& waves, Mood mood);
/// What drifts through the picture by itself.
void drift(Frame& out, Mood mood, double clock, float power, float amount, const Camera& camera);
/// What goes on in the place behind (place.cpp): where one stands in it, what flies there, what the music sets off.
void behind(Frame& out, Mood mood, double clock, float power, float amount, const Camera& camera);
/// How a note's light wavers: a flame's, or the sun through water.
float waver(Mood mood, double clock, std::uint32_t seed) noexcept;

// The drawn moods' own (moods_drawn.cpp), which the above call: what comes off a note and how often, its strike, the air.
struct Painter;
struct Random;
float shedEvery(Mood mood) noexcept; // seconds
void shedDrawn(const Painter& paint, Mood mood, Random& r, Vec3 from, float t, const Strike& s, float light);
void strikeDrawn(const Painter& paint, Mood mood, Random& r, Vec3 foot, const Strike& s, float hard, float light, float amount);
void driftDrawn(const Painter& paint, Mood mood, double clock, float power, float amount, const Camera& camera);

} // namespace pf::stage
