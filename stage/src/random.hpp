// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cmath>
#include <cstdint>

namespace pf::stage {

/// A small generator, seeded by what a spark belongs to: the same spark at every drawing.
struct Random {
    std::uint32_t s;
    explicit Random(std::uint32_t seed) : s(seed * 2654435761u + 1013904223u) { if (s == 0) s = 1; next(); next(); }
    std::uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uniform() noexcept { return (float) (next() >> 8) / 16777216.0f; }
    float between(float a, float b) noexcept { return a + (b - a) * uniform(); }
    float normal() noexcept { return std::sqrt(-2.0f * std::log(uniform() + 1e-6f)) * std::cos(6.2831853f * uniform()); }
};

} // namespace pf::stage
