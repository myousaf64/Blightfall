#include "ops/terrain.hpp"

#include "noise/noise.hpp"

#include <cmath>
#include <stdexcept>

static void require(bool ok, const char* message) {
    if (!ok) {
        throw std::invalid_argument(message);
    }
}

// The center of a pixel in noise cells.
static float cell_at(int pixel, int size, int scale) {
    return static_cast<float>((pixel + 0.5) / size * scale);
}

Image heightmap(const HeightmapParams& params, std::uint64_t seed, int size) {
    require(params.scale >= 1, "heightmap: scale must be 1 or more");
    require(params.octaves >= 1 && params.octaves <= 16, "heightmap: octaves must be 1 to 16");
    require(std::isfinite(params.warp), "heightmap: warp must be finite");

    Image out(size, 1);
    const std::uint32_t period = static_cast<std::uint32_t>(params.scale);
    for (int y = 0; y < size; ++y) {
        const float v = cell_at(y, size, params.scale);
        for (int x = 0; x < size; ++x) {
            const float u = cell_at(x, size, params.scale);
            out.at(x, y, 0) = warp_noise(u, v, seed, period, params.octaves, params.warp);
        }
    }
    return out;
}

Image biomes(const Image& height, const BiomesParams& params, std::uint64_t seed) {
    require(height.channels() == 1, "biomes: height must have 1 channel");
    require(params.deep_water >= 0.0f && params.deep_water <= params.shallow_water &&
                params.shallow_water <= params.sand && params.sand <= params.rock &&
                params.rock <= params.snow && params.snow <= 1.0f,
            "biomes: height limits must be 0 to 1 in ascending order");
    require(std::isfinite(params.rock_slope) && params.rock_slope >= 0.0f,
            "biomes: rock_slope must be finite and 0 or more");
    require(params.forest >= 0.0f && params.forest <= 1.0f, "biomes: forest must be 0 to 1");
    require(params.moisture_scale >= 1, "biomes: moisture_scale must be 1 or more");

    const int size = height.size();
    const std::uint32_t period = static_cast<std::uint32_t>(params.moisture_scale);
    const auto biome_at = [&](int x, int y) {
        const float h = height.at(x, y, 0);
        if (!(h >= params.deep_water)) return Biome::deep_water;  // Also for NaN.
        if (h < params.shallow_water) return Biome::shallow_water;

        // The 2 pixels are 2 / size apart.
        const double right = (double{height.at((x + 1) % size, y, 0)} -
                              height.at((x + size - 1) % size, y, 0)) * 0.5 * size;
        const double down = (double{height.at(x, (y + 1) % size, 0)} -
                             height.at(x, (y + size - 1) % size, 0)) * 0.5 * size;
        const double slope = std::sqrt(right * right + down * down);
        if (std::isfinite(slope) && slope > params.rock_slope) return Biome::rock;
        if (h < params.sand) return Biome::sand;
        if (h >= params.snow) return Biome::snow;
        if (h >= params.rock) return Biome::rock;

        const float moisture = fbm_noise(cell_at(x, size, params.moisture_scale),
                                         cell_at(y, size, params.moisture_scale), seed, period);
        return moisture >= params.forest ? Biome::forest : Biome::grass;
    };

    Image out(size, 3);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const auto& color = kBiomeColors[static_cast<std::size_t>(biome_at(x, y))];
            for (int c = 0; c < 3; ++c) out.at(x, y, c) = color[static_cast<std::size_t>(c)];
        }
    }
    return out;
}
