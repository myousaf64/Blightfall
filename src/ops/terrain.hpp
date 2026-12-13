#pragma once

#include "core/image.hpp"

#include <cstdint>

// Terrain operators. The rules in ops/ops.hpp apply here too.

struct HeightmapParams {
    int scale = 4;      // Noise cells per tile side in the first octave, 1 or more.
    int octaves = 6;    // 1 to 16.
    float warp = 0.5f;  // Largest domain warp in noise cells. Finite. 0 = plain fBm.
};

// 1-channel height from fBm with domain warp. It tiles in x and in y. The range is 0 to 1, but
// most heights are between 0.25 and 0.75. There is no stretch to the full range, because the
// minimum and the maximum of an image change with its size.
Image heightmap(const HeightmapParams& params, std::uint64_t seed, int size);
