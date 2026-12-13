#include "ops/terrain.hpp"

#include "core/rng.hpp"
#include "noise/noise.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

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

Image erode(const Image& height, const ErodeParams& params, std::uint64_t seed) {
    const auto unit = [](float value) { return value >= 0.0f && value <= 1.0f; };
    require(height.channels() == 1, "erode: height must have 1 channel");
    require(unit(params.density), "erode: density must be 0 to 1");
    require(params.radius >= 0 && params.radius <= 16, "erode: radius must be 0 to 16");
    require(params.lifetime >= 1 && params.lifetime <= 1024, "erode: lifetime must be 1 to 1024");
    require(unit(params.inertia), "erode: inertia must be 0 to 1");
    require(std::isfinite(params.capacity) && params.capacity >= 0.0f,
            "erode: capacity must be finite and 0 or more");
    require(unit(params.erosion), "erode: erosion must be 0 to 1");
    require(unit(params.deposition), "erode: deposition must be 0 to 1");
    require(unit(params.evaporation), "erode: evaporation must be 0 to 1");

    const int size = height.size();
    Image out(size, 1);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float h = height.at(x, y, 0);
            out.at(x, y, 0) = h > 0.0f ? std::min(h, 1.0f) : 0.0f;  // NaN gives 0.
        }
    }

    // A cone. The weights have the sum 1.
    struct Dab {
        int x, y;
        double weight;
    };
    std::vector<Dab> brush;
    double total = 0.0;
    for (int y = -params.radius; y <= params.radius; ++y) {
        for (int x = -params.radius; x <= params.radius; ++x) {
            const double weight = params.radius + 1 - std::sqrt(static_cast<double>(x * x + y * y));
            if (weight <= 0.0) continue;
            brush.push_back({x, y, weight});
            total += weight;
        }
    }
    for (Dab& dab : brush) dab.weight /= total;

    // Adds the amount around a position, or removes it if it is negative. Each height stays in
    // 0 to 1. Returns the sum of the real changes.
    const auto spread = [&](double px, double py, double amount) {
        const int cx = static_cast<int>(px + 0.5) + size * 16;  // Not negative at radius 16.
        const int cy = static_cast<int>(py + 0.5) + size * 16;
        double change = 0.0;
        for (const Dab& dab : brush) {
            float& h = out.at((cx + dab.x) % size, (cy + dab.y) % size, 0);
            const double before = h;
            h = static_cast<float>(std::clamp(before + amount * dab.weight, 0.0, 1.0));
            change += h - before;
        }
        return change;
    };

    // Bilinear height and gradient. A position is 0 or more and below size.
    struct Sample {
        double height, gx, gy;
    };
    const auto sample = [&](double px, double py) {
        const int x = static_cast<int>(px);
        const int y = static_cast<int>(py);
        const double u = px - x;
        const double v = py - y;
        const double a = out.at(x, y, 0);
        const double b = out.at((x + 1) % size, y, 0);
        const double c = out.at(x, (y + 1) % size, 0);
        const double d = out.at((x + 1) % size, (y + 1) % size, 0);
        const double top = a + (b - a) * u;
        const double bottom = c + (d - c) * u;
        return Sample{top + (bottom - top) * v, (b - a) * (1.0 - v) + (d - c) * v,
                      (c - a) * (1.0 - u) + (d - b) * u};
    };

    // A step is 1 pixel, so one turn is sufficient. A tiny negative value can round up to size.
    const auto wrap = [size](double p) {
        if (p < 0.0) p += size;
        return p >= size ? p - size : p;
    };

    constexpr int kMaxDroplets = 262144;  // The cap. Images of size 1024 and more reach it.
    const int droplets = static_cast<int>(std::min(size * size / 4, kMaxDroplets) *
                                          double{params.density});
    const double inertia = params.inertia;
    Rng rng(seed);
    for (int i = 0; i < droplets; ++i) {
        double x = double{rng.next_float()} * size;
        double y = double{rng.next_float()} * size;
        double dx = 0.0;
        double dy = 0.0;
        double water = 1.0;
        double sediment = 0.0;
        for (int step = 0; step < params.lifetime; ++step) {
            // On flat land the droplet keeps its direction. Without a direction it ends.
            const Sample here = sample(x, y);
            const double slope = std::sqrt(here.gx * here.gx + here.gy * here.gy);
            if (slope > 0.0) {
                dx = dx * inertia - here.gx / slope * (1.0 - inertia);
                dy = dy * inertia - here.gy / slope * (1.0 - inertia);
            }
            const double length = std::sqrt(dx * dx + dy * dy);
            if (!(length > 0.0)) break;
            dx /= length;
            dy /= length;
            const double next_x = wrap(x + dx);
            const double next_y = wrap(y + dy);

            const double drop = here.height - sample(next_x, next_y).height;
            const double limit = std::max(drop, 0.0) * water * params.capacity;
            double amount = 0.0;
            if (drop < 0.0) {
                amount = std::min(sediment, -drop);  // Uphill: fill the pit.
            } else if (sediment > limit) {
                amount = (sediment - limit) * params.deposition;
            } else {
                amount = -std::min((limit - sediment) * params.erosion, drop);
            }
            sediment -= spread(x, y, amount);
            water *= 1.0 - params.evaporation;
            x = next_x;
            y = next_y;
        }
        spread(x, y, sediment);
    }
    return out;
}
