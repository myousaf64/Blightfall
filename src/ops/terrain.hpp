#pragma once

#include "core/image.hpp"

#include <array>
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

enum class Biome { deep_water, shallow_water, sand, grass, forest, rock, snow };

// The RGB color of each biome, in the order of the enum.
inline constexpr std::array<std::array<float, 3>, 7> kBiomeColors = {{
    {0.05f, 0.15f, 0.35f},
    {0.15f, 0.40f, 0.60f},
    {0.80f, 0.72f, 0.50f},
    {0.35f, 0.55f, 0.20f},
    {0.12f, 0.32f, 0.13f},
    {0.42f, 0.39f, 0.36f},
    {0.95f, 0.96f, 0.98f},
}};

struct BiomesParams {
    // Height limits, 0 to 1 in ascending order. A biome ends below its limit. Equal limits leave
    // out the biome between them. The defaults fit the heights that heightmap gives.
    float deep_water = 0.40f;
    float shallow_water = 0.46f;
    float sand = 0.48f;
    float rock = 0.60f;  // Rock starts here. Grass and forest are between sand and rock.
    float snow = 0.65f;  // Snow starts here.

    float rock_slope = 6.0f;  // Land above this slope is rock. Finite, 0 or more.
    float forest = 0.5f;      // Forest starts at this moisture, 0 to 1. Below it is grass.
    int moisture_scale = 6;   // Moisture noise cells per tile side, 1 or more.
};

// Maps a 1-channel height to the colors above, with hard borders. The seed sets the moisture.
// The slope is the height change per tile side, from central differences that wrap at the edges.
// A slope that is not finite counts as flat. A NaN height gives deep water.
// Rock cover grows a little with the image size, because small images do not resolve the fine
// octaves.
Image biomes(const Image& height, const BiomesParams& params, std::uint64_t seed);

struct ErodeParams {
    float density = 1.0f;      // Part of the largest droplet count, 0 to 1. 0 = no change.
    int radius = 2;            // Brush radius in pixels, 0 to 16.
    int lifetime = 64;         // Most steps per droplet, 1 to 1024. A step is 1 pixel long.
    float inertia = 0.6f;      // 0 to 1. 0 = straight downhill. 1 = no droplet can start.
    float capacity = 16.0f;    // Sediment limit per unit of drop and water. Finite, 0 or more.
    float erosion = 0.1f;      // Part of the free capacity that a step erodes, 0 to 1.
    float deposition = 0.05f;  // Part of the excess sediment that a step drops, 0 to 1.
    float evaporation = 0.02f; // Part of the water that a step loses, 0 to 1.
};

// Droplet hydraulic erosion of a 1-channel height. It wraps at the edges. The range is 0 to 1.
// The input is clamped to 0 to 1 first, and NaN counts as 0. Material moves, it is not lost. The
// one exception is sediment that has no space below height 1 where a droplet ends.
// The largest droplet count is min(size * size / 4, 262144). At size 1 it is 0.
// What changes with the size: the radius and the steps are pixels, so valleys are narrower and
// shorter relative to the tile in a larger image, and their depth goes down with their width.
// Above size 1024 the cap also makes the droplets per pixel fewer. The mean height change at size
// 4096 is about 2% of the change at size 512.
Image erode(const Image& height, const ErodeParams& params, std::uint64_t seed);
