// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <vector>

namespace pf::stage {

/// The matter the living moods are made of (flames, water, nebulae): a cube of noise `size` texels a side that repeats
/// without a seam, four values a texel between 0 and 1: smooth hills, clouds (four sizes of hills added), cells (1 at
/// their middle), other clouds. Made once, on the processor: the shaders read it instead of computing it many times a
/// pixel.
std::vector<float> noiseCube(int size);

} // namespace pf::stage
