// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <string>

namespace pf {

/// One lamp over the 3D piano, told by what it does: on the keys, on the hands, the shade each throws on the other and a
/// finger on the next one.
struct StageLamp {
    float power = 0;     // 0: off; 50 as strong as the lamp of a piano is made; 100 three times that
    float warmth = 0;    // the blue of a clear sky (-100), white (0), a candle (100)
    float hue = 0;       // a coloured glass before it: which colour (degrees)...
    float tint = 0;      // ...and how much of it (0 to 100)
    float side = 0;      // where it stands, from the stool: at the left (-100), behind the keys (0), at the right (100)
    float height = 45;   // how high over them, in degrees
    float nearness = 0;  // 0 far away, as the sun, the same on every key; 100 on the piano, lighting what is about it
    float softness = 50; // 0 a point, whose shades are cut out; 100 as wide as a window
    float flicker = 0;   // how much it trembles, and the shades with it, like a flame
    bool operator==(const StageLamp&) const = default;
};

/// The light of the place around it: up to three lamps, and what there is of light everywhere else.
struct StageLight {
    static constexpr int kLamps = 3;
    float own = 0;      // 0: the light each mood has of its own (kMoodLights); 1: this one
    float shadows = 50; // how dark is what no lamp reaches: hardly (0), black (100)
    StageLamp lamps[kLamps];
    bool operator==(const StageLight&) const = default;
};

/// A lamp's numbers, in the order they are written in, their names and how far each goes.
struct LampNumber { const char* name; float StageLamp::*of; float low, high; };
inline constexpr LampNumber kLampNumbers[] = {
    { "power", &StageLamp::power, 0, 100 }, { "warmth", &StageLamp::warmth, -100, 100 }, { "hue", &StageLamp::hue, 0, 360 }, { "tint", &StageLamp::tint, 0, 100 }, { "side", &StageLamp::side, -100, 100 },
    { "height", &StageLamp::height, 8, 88 }, { "nearness", &StageLamp::nearness, 0, 100 }, { "softness", &StageLamp::softness, 0, 100 }, { "flicker", &StageLamp::flicker, 0, 100 }
};

/// A light's colour (linear, sRGB's primaries).
struct LampColour { float r = 0, g = 0, b = 0; };

/// The temperature its warmth stands for, in kelvins: evenly to the eye, which counts in their inverses.
inline float lampKelvins(float warmth) noexcept
{
    const float w = std::clamp(warmth / 100.0f, -1.0f, 1.0f);
    return 1e6f / (154.0f + (w < 0.0f ? 100.0f : 370.0f) * w); // 18500 at one end, 6500 (a screen's white) in the middle, 1900 at the other
}

/// The colour of a lamp, as bright to the eye whatever it is, but for the deepest ones.
inline LampColour lampColour(float warmth, float hue = 0, float tint = 0) noexcept
{
    // What glows at that temperature (the curve of Kim and others for the colour of a black body, from 1667 to 25000 K).
    const float k = 1000.0f / lampKelvins(warmth);
    const float x = k > 0.25f ? ((-0.2661239f * k - 0.2343589f) * k + 0.8776956f) * k + 0.179910f : ((-3.0258469f * k + 2.1070379f) * k + 0.2226347f) * k + 0.240390f;
    const float y = k > 0.45f ? ((-1.1063814f * x - 1.34811020f) * x + 2.18555832f) * x - 0.20219683f
                  : k > 0.25f ? ((-0.9549476f * x - 1.37418593f) * x + 2.09137015f) * x - 0.16748867f
                              : ((3.0817580f * x - 5.87338670f) * x + 3.75112997f) * x - 0.37001483f;
    const float X = x / y, Z = (1.0f - x - y) / y;
    LampColour c { std::max(3.2406f * X - 1.5372f - 0.4986f * Z, 0.0f), std::max(-0.9689f * X + 1.8758f + 0.0415f * Z, 0.0f), std::max(0.0557f * X - 0.2040f + 1.0570f * Z, 0.0f) };
    if (const float a = std::clamp(tint / 100.0f, 0.0f, 1.0f); a > 0.0f) {
        const float h = std::fmod(std::fmod(hue / 60.0f, 6.0f) + 6.0f, 6.0f);
        const auto channel = [h](float n) { const float m = std::fmod(n + h, 6.0f); return 1.0f - std::max(0.0f, std::min({ m, 4.0f - m, 1.0f })); };
        const float r = channel(5.0f), g = channel(3.0f), b = channel(1.0f), light = 1.0f / std::max(0.2126f * r + 0.7152f * g + 0.0722f * b, 0.30f);
        c = { c.r + (r * light - c.r) * a, c.g + (g * light - c.g) * a, c.b + (b * light - c.b) * a };
    }
    return c;
}

/// What a light does where it falls.
struct LitBy {
    static constexpr float kMiddle[3] { 26.0f, 0.3f, 3.5f }; // of the keyboard, in white keys
    struct Lamp {
        float at[4] {}; // toward it from a point p (x along the keys, y up, z to the player): at.xyz - p at.w, whose length is 1 from the middle of
                        // the keyboard; its light goes by the inverse of that length's square (at.w 0: far away, the same everywhere)
        float wide = 0; // the tangent of the angle half of it is seen under from there
        LampColour light;
    };
    int count = 0; // how many are on: the first ones
    Lamp lamps[StageLight::kLamps];
    LampColour rest; // what comes from everywhere else, a little bluer than the lamps, and fills their shades
};
inline LitBy litBy(const StageLight& l, double seconds = 0) noexcept
{
    constexpr float kDegree = 3.14159265f / 180.0f, kNearest = 30.0f; // (a candle stands 70 cm from the middle)
    const auto share = [](float v) { return std::clamp(v, 0.0f, 100.0f) * 0.01f; };
    const float dark = share(l.shadows), around = 0.020f * std::pow(4.0f, 1.0f - 2.0f * dark);
    LitBy by;
    int which = 0;
    for (const StageLamp& s : l.lamps) {
        ++which;
        if (!(s.power > 0.0f))
            continue;
        // A flame: three paces that never fall together, nor do those of two candles, and it sways.
        const float t = (float) std::fmod(seconds, 3600.0) + 71.0f * (float) which, lively = share(s.flicker);
        const float beat = 1.0f + lively * (0.17f * std::sin(11.3f * t) + 0.13f * std::sin(17.9f * t + 1.0f) + 0.09f * std::sin(26.0f * t + 2.0f));
        const float side = (std::clamp(s.side, -100.0f, 100.0f) * 0.9f + lively * (2.2f * std::sin(4.7f * t) + 1.6f * std::sin(9.1f * t + 0.7f))) * kDegree;
        const float height = (std::clamp(s.height, 8.0f, 88.0f) + lively * 1.8f * std::sin(7.3f * t + 0.4f)) * kDegree;
        const float way[3] { std::sin(side) * std::cos(height), std::sin(height), -std::cos(side) * std::cos(height) };
        const float soft = share(s.softness), power = std::pow(2.0f * share(s.power), 1.585f) * beat;
        LitBy::Lamp& to = by.lamps[by.count++];
        to.at[3] = share(s.nearness) / kNearest;
        for (int i = 0; i < 3; ++i)
            to.at[i] = way[i] + LitBy::kMiddle[i] * to.at[3];
        to.wide = 0.012f + 0.52f * soft * soft;
        const float lamp = 0.335f * power * (0.80f + 0.40f * dark), rest = around * std::pow(power, 0.85f);
        const LampColour c = lampColour(s.warmth, s.hue, s.tint), r = lampColour(0.5f * s.warmth, s.hue, 0.6f * s.tint);
        to.light = { c.r * lamp, c.g * lamp, c.b * lamp };
        by.rest = { by.rest.r + 0.86f * r.r * rest, by.rest.g + r.g * rest, by.rest.b + 1.36f * r.b * rest };
    }
    return by;
}

/// A light in writing, in whole numbers, for the settings and the stage's --lamp: the shades, then each lamp that is on, its
/// numbers in the order of kLampNumbers. 50/50,6,0,0,-72,41,35,50,0
inline std::string textOf(const StageLight& l)
{
    std::string text = std::to_string(std::lround(l.shadows));
    for (const StageLamp& s : l.lamps)
        if (s.power > 0.0f)
            for (const LampNumber& n : kLampNumbers)
                text += (&n == kLampNumbers ? "/" : ",") + std::to_string(std::lround(s.*n.of));
    return text;
}
/// And back (what is missing stays as a lamp is by itself); false if it is not one.
inline bool lightFrom(const char* text, StageLight& out)
{
    StageLight l;
    l.own = 1.0f;
    char* end = nullptr;
    const auto number = [&](float low, float high) { const long v = std::strtol(text, &end, 10); const bool there = end != text; text = end; return there ? std::clamp((float) v, low, high) : NAN; };
    l.shadows = number(0, 100);
    if (std::isnan(l.shadows))
        return false;
    for (int i = 0; *text == '/'; ++i) {
        if (i == StageLight::kLamps)
            return false;
        for (const LampNumber& n : kLampNumbers) {
            if (*text != (&n == kLampNumbers ? '/' : ','))
                break;
            ++text;
            const float v = number(n.low, n.high);
            if (std::isnan(v))
                return false;
            l.lamps[i].*n.of = v;
        }
    }
    if (*text != 0)
        return false;
    out = l;
    return true;
}

/// Those given by name (the application's list, and the stage's --lamp): power, warmth, hue, tint, side, height, nearness,
/// softness, flicker.
struct NamedLight { const char* name; StageLight light; };
inline constexpr NamedLight kStageLights[] = {
    { "Piano lamp", { 1, 50, { { 50, 6, 0, 0, -72, 41, 30, 50, 0 } } } },
    { "Daylight", { 1, 28, { { 58, -10, 0, 0, 62, 50, 0, 85, 0 }, { 14, -40, 0, 0, -60, 60, 0, 100, 0 } } } },                                    // a window at the right, and the sky
    { "Studio", { 1, 18, { { 50, 0, 0, 0, -52, 55, 0, 85, 0 }, { 36, 0, 0, 0, 60, 50, 0, 100, 0 }, { 24, -6, 0, 0, 5, 28, 0, 60, 0 } } } },     // a photographer's three
    { "Low sun", { 1, 48, { { 58, 27, 0, 0, -88, 27, 0, 22, 0 }, { 16, -45, 0, 0, 60, 50, 0, 100, 0 } } } },                                     // the end of an afternoon
    { "Candles", { 1, 60, { { 37, 28, 0, 0, -64, 32, 85, 45, 55 }, { 32, 32, 0, 0, 68, 30, 95, 45, 60 } } } },
    { "Moonlight", { 1, 60, { { 35, -60, 222, 16, 66, 44, 0, 18, 0 } } } },
    { "Spotlights", { 1, 80, { { 33, 0, 0, 0, -8, 68, 30, 8, 0 }, { 33, 0, 214, 62, -86, 34, 55, 12, 0 }, { 32, 10, 30, 58, 86, 34, 55, 12, 0 } } } },
    { "Neon signs", { 1, 58, { { 46, 0, 318, 55, -86, 34, 45, 45, 0 }, { 46, 0, 190, 60, 86, 34, 45, 45, 0 } } } },                               // pink at the left, blue at the right
    { "Lagoon", { 1, 50, { { 48, 0, 186, 32, 70, 42, 20, 55, 0 }, { 26, 0, 262, 55, -82, 36, 30, 50, 0 } } } },
    { "Rose and gold", { 1, 46, { { 48, 0, 340, 26, -72, 42, 20, 60, 0 }, { 28, 36, 40, 25, 80, 34, 35, 45, 0 } } } },
    { "Red room", { 1, 62, { { 42, 0, 4, 46, -84, 34, 40, 40, 0 }, { 16, 0, 226, 70, 84, 30, 30, 40, 0 } } } },
    { "Notes alone", { 1, 30, { { 10, 0, 0, 0, -72, 41, 0, 60, 0 } } } },                                                                        // theirs, and just enough to guess the hands
};
/// The one this is, or nullptr: one of the user's own.
inline const NamedLight* stageLightOf(const StageLight& l)
{
    const std::string text = textOf(l);
    for (const NamedLight& n : kStageLights)
        if (textOf(n.light) == text)
            return &n;
    return nullptr;
}

/// The light of each mood (stage/src/scene.hpp, Mood, in its order), when none is asked for: a lamp near white on the hands,
/// so that a skin stays one, and from the other side the colour of the place.
inline constexpr StageLight kMoodLights[] = {
    { 0, 50, { { 50, 6, 0, 0, -72, 41, 30, 50, 0 } } },                                                                    // glass: the lamp on the piano
    { 0, 48, { { 45, -4, 196, 8, -60, 48, 0, 62, 0 }, { 24, 0, 184, 60, 82, 34, 30, 50, 0 } } },                           // water
    { 0, 58, { { 40, 17, 16, 5, -68, 33, 60, 42, 45 }, { 28, 30, 12, 20, 76, 28, 75, 42, 60 } } },                         // fire
    { 0, 46, { { 53, 10, 95, 5, -62, 50, 0, 45, 0 }, { 14, 0, 120, 45, 78, 40, 0, 70, 0 } } },                             // nature: a sun through leaves
    { 0, 58, { { 41, -8, 252, 9, 66, 42, 0, 34, 0 }, { 18, 0, 286, 50, -84, 32, 30, 45, 0 } } },                           // cosmos
    { 0, 56, { { 42, -20, 214, 9, -66, 46, 0, 60, 0 } } },                                                                 // storm
    { 0, 40, { { 54, -30, 205, 4, -70, 44, 0, 60, 0 }, { 16, 0, 262, 40, 80, 34, 0, 60, 0 } } },                           // ice
    { 0, 54, { { 48, 16, 0, 0, -74, 38, 30, 40, 0 }, { 20, 34, 36, 22, 80, 30, 40, 40, 0 } } },                            // gold
    { 0, 56, { { 36, 0, 300, 4, -36, 56, 0, 70, 0 }, { 26, 0, 318, 60, -90, 30, 50, 45, 0 }, { 27, 0, 188, 70, 90, 30, 50, 45, 0 } } }, // neon: a sign on either side
    { 0, 40, { { 51, 4, 340, 4, -58, 50, 0, 68, 0 }, { 17, 8, 344, 22, 80, 36, 0, 60, 0 } } },                             // blossom
    { 0, 38, { { 65, 9, 0, 0, -56, 52, 0, 16, 0 }, { 18, -40, 205, 20, 66, 50, 0, 100, 0 } } },                            // summer: a high sun, its shades cut out, and the sky
    { 0, 54, { { 45, 22, 22, 5, -70, 37, 45, 46, 18 }, { 24, 0, 226, 50, 80, 36, 0, 60, 0 } } },                           // festival: the lanterns, the night
    { 0, 55, { { 43, -4, 256, 9, 70, 39, 0, 44, 0 }, { 18, 14, 334, 38, -86, 28, 0, 50, 0 } } },                           // comet: what is left of the evening
    { 0, 55, { { 44, -12, 194, 12, 64, 42, 0, 44, 0 }, { 18, 20, 20, 40, -86, 26, 0, 50, 0 } } },                          // tide: a moon on the water
    { 0, 45, { { 48, 2, 312, 8, -70, 44, 0, 58, 0 }, { 24, 10, 44, 45, 80, 38, 20, 50, 0 } } },                            // magic
    { 0, 60, { { 43, 4, 334, 8, -80, 37, 0, 30, 0 }, { 19, 0, 262, 55, 82, 32, 30, 40, 0 } } },                            // aura
    { 0, 62, { { 48, -4, 238, 5, -46, 56, 20, 16, 0 }, { 22, 0, 304, 60, 86, 38, 45, 20, 0 }, { 23, 0, 186, 62, -90, 34, 45, 20, 0 } } }, // concert: three spots
    { 0, 44, { { 52, 3, 0, 0, -60, 48, 0, 60, 0 } } },                                                                     // tiles: a plain lamp
};
inline constexpr StageLight moodLight(int mood) noexcept { return kMoodLights[mood >= 0 && mood < (int) std::size(kMoodLights) ? mood : 0]; }

} // namespace pf
