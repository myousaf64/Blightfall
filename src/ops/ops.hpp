#pragma once

#include "core/image.hpp"

#include <array>
#include <cstdint>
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

struct BricksParams {
    int columns = 4;         // Bricks per row, 1 or more.
    int rows = 8;            // 1 or more. Must be even if row_offset is not 0.
    float mortar = 0.01f;    // Joint width as a fraction of the tile. Less than a brick side.
    float row_offset = 0.5f; // Shift of each second row as a fraction of a brick, 0 to 1.
    float bevel = 0.01f;     // Width of the edge slope as a fraction of the tile. 0 = hard edge.
    float variation = 0.2f;  // 0 to 1. The top of a brick is at 1 - variation * random value.
};

// 1-channel height: 0 in the mortar, up to 1 on a brick. It tiles in x and in y. An odd row count
// with an offset puts 2 equal rows together at the tile border, so it is an error.
Image bricks(const BricksParams& params, std::uint64_t seed, int size);

enum class CellsMode {
    distance,  // Distance to the nearest point in cells, the same as worley_noise.
    border,    // Distance to the second nearest point minus that distance. 0 at a cell border.
    value,     // One random value for each cell.
};

struct CellsParams {
    CellsMode mode = CellsMode::distance;
    int count = 8;  // Cells per tile side, 1 or more.
};

// 1-channel Worley cells. It tiles in x and in y. The output is clamped to 0..1.
Image cells(const CellsParams& params, std::uint64_t seed, int size);

struct WarpParams {
    // Finite. The move is (offset - 0.5) * amount, as a fraction of the image size. Offsets of
    // 0 to 1 move a pixel by at most half the amount. A negative amount moves the other way.
    float amount = 0.1f;
};

// Each output pixel reads the input at its own position plus the move, with bilinear sampling.
// The offset images have the input size and 1 channel. offset_x moves to the right and offset_y
// moves down. Use the same image for both to warp along the diagonal. An offset of 0.5 means no
// move, and so does an offset that is not finite. Edge rule: the image wraps.
Image warp(const Image& input, const Image& offset_x, const Image& offset_y,
           const WarpParams& params);

struct NormalParams {
    // Finite. The depth of a height change of 1, as a fraction of the image size, so the result
    // looks the same at each size. A negative strength turns bumps into dents.
    float strength = 0.1f;
};

// Makes a tangent-space normal map from a 1-channel height. The 3 output channels hold
// n * 0.5 + 0.5. The y axis is OpenGL style: green above 0.5 points to the top of the image
// (row 0). Invert green for DirectX. Central differences that wrap at the edges. A flat height
// gives exactly (0.5, 0.5, 1). A slope that is not finite counts as flat.
Image normal_from_height(const Image& height, const NormalParams& params);
