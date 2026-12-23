// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

namespace pf {

/// A colour of skin: what comes back of a white light (linear, sRGB's primaries).
struct SkinColour { float r = 0, g = 0, b = 0; };

/// The skin of the 3D piano's hands. `depth`: from the fairest (0) to the darkest (100), evenly to the eye. `undertone`:
/// what it leans to, the rose (to -100) or the gold, then the olive (to 100). How light it is does not change with it.
inline SkinColour skinColour(float depth, float undertone) noexcept
{
    constexpr SkinColour all[6] = { { 0.66f, 0.44f, 0.345f }, { 0.56f, 0.345f, 0.245f }, { 0.425f, 0.245f, 0.160f }, { 0.272f, 0.143f, 0.090f }, { 0.148f, 0.077f, 0.051f }, { 0.068f, 0.038f, 0.029f } };
    const float x = std::clamp(depth / 20.0f, 0.0f, 5.0f), u = std::clamp(undertone / 100.0f, -1.0f, 1.0f);
    const int i = std::min((int) x, 4);
    const float t = x - (float) i, rose = std::max(-u, 0.0f), gold = std::max(u, 0.0f);
    const auto between = [t](float a, float b) { return a + (b - a) * t; };
    return { between(all[i].r, all[i + 1].r) * (1.0f + 0.06f * rose - 0.03f * gold), between(all[i].g, all[i + 1].g) * (1.0f - 0.08f * rose + 0.05f * gold),
             between(all[i].b, all[i + 1].b) * (1.0f + 0.05f * rose - 0.27f * gold) };
}

/// Those given by name (the application's list, and the stage's --skin).
struct SkinTint { const char* name; float depth, undertone; };
inline constexpr SkinTint kSkinTints[] = {
    { "Porcelain", 0, -30 }, { "Ivory", 8, 45 }, { "Rose", 14, -90 }, { "Peach", 25, 0 }, { "Sand", 31, 60 }, { "Olive", 42, 100 },
    { "Amber", 50, 45 }, { "Copper", 59, 0 }, { "Bronze", 67, 60 }, { "Chestnut", 76, 15 }, { "Mahogany", 86, -10 }, { "Ebony", 97, 0 }
};
/// The one these are, or nullptr: a colour between them.
inline const SkinTint* skinTintOf(float depth, float undertone) noexcept
{
    for (const SkinTint& t : kSkinTints)
        if (std::fabs(t.depth - depth) < 0.5f && std::fabs(t.undertone - undertone) < 0.5f)
            return &t;
    return nullptr;
}

} // namespace pf
