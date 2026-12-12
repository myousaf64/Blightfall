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

// Distance to the nearest random point. Each cell holds 1 point. The output is the distance in
// cells: 0 at a point, 1 at a distance of 1 cell or more.
float worley_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0);

// The cell that owns a position: the cell with the nearest random point.
struct WorleyCell {
    float f1;     // Distance to the nearest point, in cells. At most sqrt(2), not clamped.
    float f2;     // Distance to the second nearest point. At most sqrt(2.5), not clamped.
    float value;  // Random value of the cell, in [0, 1).
};

// Uses the same points as worley_noise.
WorleyCell worley_cell(float x, float y, std::uint64_t seed, std::uint32_t period = 0);

// The functions below add octaves of Perlin noise. Each octave has twice the frequency and half
// the amplitude of the octave before it. octaves is clamped to 1 .. 16. Octave n has the period
// period * 2^n. An octave is left out if its period is above 2^32 - 1.

// Weighted mean of the octaves.
float fbm_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0, int octaves = 5);

// Sharp bright lines where the Perlin noise of an octave crosses its middle value.
float ridged_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0,
                   int octaves = 5);

// fBm at a point that 2 other fBm noises move. strength is the largest move in x and in y, in
// cells. It must be finite.
float warp_noise(float x, float y, std::uint64_t seed, std::uint32_t period = 0, int octaves = 5,
                 float strength = 1.0f);
