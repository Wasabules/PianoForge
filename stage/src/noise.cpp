// SPDX-License-Identifier: AGPL-3.0-or-later

#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace pf::stage {

namespace {

std::uint32_t mix(int x, int y, int z, std::uint32_t seed)
{
    std::uint32_t h = seed + (std::uint32_t) x * 374761393u + (std::uint32_t) y * 668265263u + (std::uint32_t) z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    h *= 2246822519u;
    return h ^ (h >> 13);
}
float unit(std::uint32_t h) { return (float) (h >> 8) / 16777216.0f; }

/// Perlin's noise on a lattice of `period` cells that joins itself, about -1 to 1.
float hills(float x, float y, float z, int period, std::uint32_t seed)
{
    const int i = (int) std::floor(x), j = (int) std::floor(y), k = (int) std::floor(z);
    const float fx = x - (float) i, fy = y - (float) j, fz = z - (float) k;
    const auto smooth = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const float u = smooth(fx), v = smooth(fy), w = smooth(fz);
    float sum = 0.0f;
    for (int c = 0; c < 8; ++c) {
        const int a = c & 1, b = (c >> 1) & 1, d = c >> 2;
        const std::uint32_t h = mix((i + a) % period, (j + b) % period, (k + d) % period, seed);
        const float gz = 2.0f * unit(h) - 1.0f, turn = 6.2831853f * unit(h * 2654435761u + 77u), flat = std::sqrt(std::max(0.0f, 1.0f - gz * gz));
        const float dotted = flat * std::cos(turn) * (fx - (float) a) + flat * std::sin(turn) * (fy - (float) b) + gz * (fz - (float) d);
        sum += dotted * (a != 0 ? u : 1.0f - u) * (b != 0 ? v : 1.0f - v) * (d != 0 ? w : 1.0f - w);
    }
    return sum * 1.5f;
}

float cells(float x, float y, float z, int period, std::uint32_t seed)
{
    const int i = (int) std::floor(x), j = (int) std::floor(y), k = (int) std::floor(z);
    float nearest = 9.0f;
    for (int c = -1; c <= 1; ++c)
        for (int b = -1; b <= 1; ++b)
            for (int a = -1; a <= 1; ++a) {
                const auto join = [period](int v) { return (v + period) % period; };
                const std::uint32_t h = mix(join(i + a), join(j + b), join(k + c), seed);
                const float dx = (float) (i + a) + unit(h) - x, dy = (float) (j + b) + unit(h * 16807u + 5u) - y, dz = (float) (k + c) + unit(h * 48271u + 9u) - z;
                nearest = std::min(nearest, dx * dx + dy * dy + dz * dz);
            }
    return std::clamp(1.0f - std::sqrt(nearest), 0.0f, 1.0f);
}

} // namespace

std::vector<float> noiseCube(int size)
{
    std::vector<float> out((std::size_t) size * (std::size_t) size * (std::size_t) size * 4);
    std::size_t at = 0;
    const auto clouds = [](float x, float y, float z, std::uint32_t seed) {
        float sum = 0.0f, part = 0.55f;
        for (int period = 4; period <= 32; period *= 2, part *= 0.5f)
            sum += part * hills(x * (float) period, y * (float) period, z * (float) period, period, seed + (std::uint32_t) period);
        return std::clamp(0.5f + 0.62f * sum, 0.0f, 1.0f);
    };
    for (int k = 0; k < size; ++k)
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) {
                const float x = (float) i / (float) size, y = (float) j / (float) size, z = (float) k / (float) size;
                out[at++] = std::clamp(0.5f + 0.5f * hills(x * 5.0f, y * 5.0f, z * 5.0f, 5, 11u), 0.0f, 1.0f);
                out[at++] = clouds(x, y, z, 101u);
                out[at++] = cells(x * 7.0f, y * 7.0f, z * 7.0f, 7, 31u);
                out[at++] = clouds(x, y, z, 907u);
            }
    return out;
}

} // namespace pf::stage
