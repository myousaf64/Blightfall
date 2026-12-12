#pragma once

#include <cstdint>

// 2D noise. One lattice cell is 1 unit wide. For an image, use normalized coordinates:
// x = (pixel + 0.5) / size * frequency.
//
// The output range of each function is [0, 1]. Equal inputs give equal bits on all builds.
// x and y must be finite. Other values give an unspecified result.
//
// period is the number of cells after which the noise repeats in x and in y. 0 = no wrap.
// For a tileable image, use a whole number for the frequency and the same number for period.

// Smooth interpolation of random lattice values.
float value_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0);

// Gradient noise on a square lattice. The output is 0.5 at each lattice point.
float perlin_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0);

// Gradient noise on a triangular lattice. It does not tile, so it has no period parameter.
float simplex_noise(float x, float y, std::uint64_t seed);
