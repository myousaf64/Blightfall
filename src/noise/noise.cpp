#include "noise/noise.hpp"

#include <algorithm>
#include <cmath>

// Maps a whole number to 0 .. period - 1. Period 0 wraps at 2^32.
static std::uint32_t wrap(double cell, std::uint32_t period) {
    const double size = period == 0 ? 4294967296.0 : static_cast<double>(period);
    const double wrapped = cell - std::floor(cell / size) * size;
    // Rounding can break the range if the cell is above 2^52. Such a cast is undefined.
    return wrapped >= 0.0 && wrapped < size ? static_cast<std::uint32_t>(wrapped) : 0u;
}

// The finalizer of SplitMix64.
static std::uint64_t mix(std::uint64_t h) {
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9u;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebu;
    return h ^ (h >> 31);
}

static std::uint64_t hash(std::uint32_t x, std::uint32_t y, std::uint64_t seed) {
    const std::uint64_t cell = (std::uint64_t{x} << 32) | y;
    return mix(mix(seed + 0x9e3779b97f4a7c15u) ^ cell);
}

// Dot product of (dx, dy) and one of 8 unit gradients.
static double gradient(std::uint64_t h, double dx, double dy) {
    const double diagonal = 0.70710678118654752;  // sqrt(0.5)
    switch (h >> 61) {
        case 0: return dx;
        case 1: return -dx;
        case 2: return dy;
        case 3: return -dy;
        case 4: return (dx + dy) * diagonal;
        case 5: return (dx - dy) * diagonal;
        case 6: return (dy - dx) * diagonal;
        default: return (-dx - dy) * diagonal;
    }
}

static double fade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

static double lerp(double a, double b, double t) { return a + (b - a) * t; }

// The clamp removes only rounding errors.
static float to_unit(double value) {
    return static_cast<float>(std::clamp(value, 0.0, 1.0));
}

// Calls corner(hash, dx, dy) for the 4 corners of the cell and blends the results.
template <typename Corner>
static double blend_corners(double x, double y, std::uint64_t seed, std::uint32_t period,
                            Corner corner) {
    const double cell_x = std::floor(x);
    const double cell_y = std::floor(y);
    const double dx = x - cell_x;
    const double dy = y - cell_y;
    const std::uint32_t x0 = wrap(cell_x, period);
    const std::uint32_t y0 = wrap(cell_y, period);
    const std::uint32_t x1 = wrap(cell_x + 1.0, period);
    const std::uint32_t y1 = wrap(cell_y + 1.0, period);
    const double u = fade(dx);
    const double top = lerp(corner(hash(x0, y0, seed), dx, dy),
                            corner(hash(x1, y0, seed), dx - 1.0, dy), u);
    const double bottom = lerp(corner(hash(x0, y1, seed), dx, dy - 1.0),
                               corner(hash(x1, y1, seed), dx - 1.0, dy - 1.0), u);
    return lerp(top, bottom, fade(dy));
}

float value_noise(float x, float y, std::uint64_t seed, std::uint32_t period) {
    return to_unit(blend_corners(x, y, seed, period, [](std::uint64_t h, double, double) {
        return static_cast<double>(h >> 32) / 4294967295.0;
    }));
}

float perlin_noise(float x, float y, std::uint64_t seed, std::uint32_t period) {
    // The blend of unit gradients is in [-sqrt(0.5), sqrt(0.5)].
    return to_unit(0.5 + blend_corners(x, y, seed, period, gradient) * 0.70710678118654752);
}

float simplex_noise(float x, float y, std::uint64_t seed) {
    const double skew = 0.36602540378443865;    // (sqrt(3) - 1) / 2
    const double unskew = 0.21132486540518712;  // (3 - sqrt(3)) / 6
    const double px = x;
    const double py = y;
    const double shift = (px + py) * skew;
    const double cell_x = std::floor(px + shift);
    const double cell_y = std::floor(py + shift);

    const auto corner = [&](double cx, double cy) {
        const double offset = (cx + cy) * unskew;
        const double dx = px - (cx - offset);
        const double dy = py - (cy - offset);
        const double falloff = 0.5 - dx * dx - dy * dy;
        if (falloff <= 0.0) {
            return 0.0;
        }
        const double squared = falloff * falloff;
        return squared * squared * gradient(hash(wrap(cx, 0), wrap(cy, 0), seed), dx, dy);
    };

    // The middle corner depends on which of the 2 triangles of the cell holds the point.
    const double origin = (cell_x + cell_y) * unskew;
    const bool lower = px - (cell_x - origin) > py - (cell_y - origin);
    const double sum = corner(cell_x, cell_y) +
                       corner(cell_x + (lower ? 1.0 : 0.0), cell_y + (lower ? 0.0 : 1.0)) +
                       corner(cell_x + 1.0, cell_y + 1.0);
    // The sum for unit gradients is in [-1 / 99.2043, 1 / 99.2043]. The factor is half of that.
    return to_unit(0.5 + sum * 49.602167);
}

// Searches the cells at most reach cells away. A point outside is at least reach away.
static WorleyCell search_cells(double x, double y, std::uint64_t seed, std::uint32_t period,
                               int reach) {
    const double cell_x = std::floor(x);
    const double cell_y = std::floor(y);
    double first = 1e9;  // Squared distances. The start value is above all results.
    double second = 1e9;
    std::uint64_t owner = 0;
    for (int j = -reach; j <= reach; ++j) {
        for (int i = -reach; i <= reach; ++i) {
            const std::uint64_t h = hash(wrap(cell_x + i, period), wrap(cell_y + j, period), seed);
            const double point_x = static_cast<double>(h >> 32) / 4294967296.0;
            const double point_y = static_cast<double>(h & 0xffffffffu) / 4294967296.0;
            const double dx = i + point_x - (x - cell_x);
            const double dy = j + point_y - (y - cell_y);
            const double squared = dx * dx + dy * dy;
            if (squared < first) {
                second = first;
                first = squared;
                owner = h;
            } else {
                second = std::min(second, squared);
            }
        }
    }
    return {static_cast<float>(std::sqrt(first)), static_cast<float>(std::sqrt(second)),
            static_cast<float>(mix(owner) >> 40) * 0x1p-24f};
}

float worley_noise(float x, float y, std::uint64_t seed, std::uint32_t period) {
    // The clamp at 1 makes a reach of 1 exact.
    return std::min(search_cells(x, y, seed, period, 1).f1, 1.0f);
}

WorleyCell worley_cell(float x, float y, std::uint64_t seed, std::uint32_t period) {
    // A reach of 2 is exact because f2 is below 2. Proof: let (u, v) be the position in its
    // cell, with u <= 0.5 and v <= 0.5 by symmetry. The point of the own cell is at most
    // sqrt(2) away. The squared distance to the point of the left cell is at most
    // (1 + u)^2 + (1 - v)^2, and to the point of the upper cell (1 - u)^2 + (1 + v)^2.
    // The smaller one is 2 + u^2 + v^2 - 2|u - v|, which is at most 2.5.
    return search_cells(x, y, seed, period, 2);
}

// Seed number n that belongs to seed.
static std::uint64_t derive(std::uint64_t seed, std::uint32_t n) { return hash(n, 0, seed); }

// Weighted mean of shape(Perlin noise in [-1, 1]) for each octave.
template <typename Shape>
static float sum_octaves(double x, double y, std::uint64_t seed, std::uint32_t period, int octaves,
                         Shape shape) {
    double sum = 0.0;
    double total = 0.0;
    double scale = 1.0;
    const int count = std::clamp(octaves, 1, 16);
    for (int n = 0; n < count; ++n) {
        const std::uint64_t octave_seed = derive(seed, static_cast<std::uint32_t>(n));
        // Perlin noise is 0 at each lattice point. The shift keeps these points apart.
        // It has only 16 bits, so the sum with a coordinate has no rounding error.
        const std::uint64_t shift = mix(octave_seed);
        const double shift_x = static_cast<double>(shift >> 48) / 65536.0;
        const double shift_y = static_cast<double>(shift & 0xffffu) / 65536.0;
        const double blend = blend_corners(x * scale + shift_x, y * scale + shift_y, octave_seed,
                                           period, gradient);
        sum += shape(blend * 1.4142135623730951) / scale;
        total += 1.0 / scale;
        if (period > 0x7fffffffu) {
            break;  // The next period does not fit in 32 bits.
        }
        period *= 2;
        scale *= 2.0;
    }
    return to_unit(sum / total);
}

static float fbm(double x, double y, std::uint64_t seed, std::uint32_t period, int octaves) {
    return sum_octaves(x, y, seed, period, octaves, [](double v) { return 0.5 + 0.5 * v; });
}

float fbm_noise(float x, float y, std::uint64_t seed, std::uint32_t period, int octaves) {
    return fbm(x, y, seed, period, octaves);
}

float ridged_noise(float x, float y, std::uint64_t seed, std::uint32_t period, int octaves) {
    return sum_octaves(x, y, seed, period, octaves, [](double v) {
        const double ridge = 1.0 - std::fabs(v);
        return ridge * ridge;
    });
}

float warp_noise(float x, float y, std::uint64_t seed, std::uint32_t period, int octaves,
                 float strength) {
    // The moves have the same period as the result, so the result tiles.
    const double move_x = 2.0 * fbm(x, y, derive(seed, 0), period, octaves) - 1.0;
    const double move_y = 2.0 * fbm(x, y, derive(seed, 1), period, octaves) - 1.0;
    return fbm(x + move_x * strength, y + move_y * strength, derive(seed, 2), period, octaves);
}
