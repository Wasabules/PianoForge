// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "random.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cmath>

namespace pf::stage {

// What the moods throw into the air, put into the frame: shared by moods.cpp (matter) and moods_drawn.cpp (drawings).

inline constexpr float kTurn = 6.2831853f;

struct Air { // where something light goes: thrown, slowed by the air, lifted or pulled, and carried by its eddies
    Vec3 from, thrown;
    float drag = 2.0f, lift = 0.4f, eddy = 0.2f, phase = 0.0f, pace = 2.0f;
    Vec3 at(float t) const
    {
        const float e = (1.0f - std::exp(-drag * t)) / drag, grown = eddy * std::min(t, 1.5f);
        return { from.x + thrown.x * e + grown * (std::sin(pace * t + phase) + 0.5f * std::sin(2.3f * pace * t + 2.1f * phase)),
                 from.y + thrown.y * e + lift * t + 0.4f * grown * std::sin(1.7f * pace * t + 3.3f * phase),
                 from.z + thrown.z * e + 0.6f * grown * std::cos(0.8f * pace * t + phase) };
    }
};

/// What a mood that is tuned (pf::StageMood) makes of whatever is thrown into the air: other things in the place of its own, larger
/// or smaller, of another colour. Those that are no matter (a flash, a ring, lightning, smoke) stay as they are.
struct Dye {
    int shape = 0;          // of pf::kStageMoodShapes (0: each its own)
    float size = 1.0f, tint = 0.0f;
    Vec3 colour;            // the brightest of its three at 1
    bool plain() const noexcept { return shape == 0 && size == 1.0f && tint == 0.0f; }
    void on(Vec3 p, float& size, Vec3& way, SpriteKind& kind, Vec3& colour, float seed) const; // (moods.cpp)
};

/// As a mood is tuned: of what a strike throws up, or of what drifts in the air, which is `usual` there; `many`: how many there are of it
/// for one of that.
Dye dyeOf(const pf::StageMood& to, bool air, SpriteKind usual, float& many) noexcept;

struct Painter {
    Frame& out;
    float reach;
    Dye dye {};
    void put(Vec3 p, float size, Vec3 way, SpriteKind kind, Vec3 colour, float light, float seed) const
    {
        if (!dye.plain())
            dye.on(p, size, way, kind, colour, seed);
        if (light > 0.003f && p.y < reach + 1.0f && p.y > -2.0f)
            out.sprites.push_back({ { p.x, p.y, p.z }, size, { way.x, way.y, way.z }, (float) kind, { colour.x * light, colour.y * light, colour.z * light }, seed });
    }
    void moving(const Air& a, float t, float size, SpriteKind kind, Vec3 colour, float light) const
    {
        const Vec3 p = a.at(t), q = a.at(std::max(0.0f, t - 0.016f));
        put(p, size, { p.x - q.x, p.y - q.y, p.z - q.z }, kind, colour, light, a.phase);
    }
    /// A petal or a leaf: which way it points, how much it faces us, turning over as it goes.
    void turning(Vec3 p, float size, float t, float phase, float pace, SpriteKind kind, Vec3 colour, float light) const
    {
        put(p, size, { phase * 3.0f + 0.9f * std::sin(pace * 0.6f * t + phase), std::cos(pace * t + phase * 2.0f), 0.0f }, kind, colour, light, phase);
    }
};

inline Vec3 pale(Vec3 c, float w) { return { c.x + w, c.y + w, c.z + w }; }
inline float fade(float t, float life, float in = 0.12f) { return std::clamp(t / (in * life), 0.0f, 1.0f) * std::pow(std::clamp(1.0f - t / life, 0.0f, 1.0f), 1.2f); }
inline Vec3 leafGreen(float u) { return { 0.10f + 0.22f * u, 0.42f, 0.05f }; }

} // namespace pf::stage
