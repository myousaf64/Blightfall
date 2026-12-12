#pragma once

#include "core/image.hpp"

#include <array>
#include <vector>

// Image operators. Each one is a pure function and runs on a single thread.
// Each one throws std::invalid_argument if an input or a parameter breaks a rule below.
// Output values are not clamped. Equal inputs give equal bits on all builds.

enum class BlendMode { mix, add, multiply, screen };

struct BlendParams {
    BlendMode mode = BlendMode::mix;
    float amount = 1.0f;  // 0 to 1. 0 gives base, 1 gives the full effect.
};

// base and top have the same size and the same channel count. The optional mask has the same
// size and 1 channel. Its values are clamped to 0..1 and multiply the amount.
Image blend(const Image& base, const Image& top, const BlendParams& params,
            const Image* mask = nullptr);

struct BlurParams {
    // Half the width of the box, as a fraction of the image size. Finite, 0 or more.
    // A box of 1 pixel or less changes nothing. 0.5 or more gives the mean of the image.
    float radius = 0.01f;
};

// 3 box passes in x and in y. Edge rule: the image wraps, so a tileable image stays tileable.
Image blur(const Image& input, const BlurParams& params);

struct ColorStop {
    float position;              // 0 to 1.
    std::array<float, 3> color;  // Finite RGB.
};

struct ColorRampParams {
    std::vector<ColorStop> stops;  // 2 or more, in ascending order of position.
};

// Maps a 1-channel image to RGB with linear interpolation between the stops.
// A value below the first stop gives the first color. A value above the last stop gives the
// last color, and so does NaN. Stops at an equal position make a hard step: a value at that
// position gives the color of the last of these stops.
Image color_ramp(const Image& input, const ColorRampParams& params);
