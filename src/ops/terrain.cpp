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
