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
