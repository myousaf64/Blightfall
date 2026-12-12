#include "noise/noise.hpp"
#include "ops/ops.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

static void require(bool ok, const char* message) {
    if (!ok) {
        throw std::invalid_argument(message);
    }
}

Image bricks(const BricksParams& params, std::uint64_t seed, int size) {
    const double columns = params.columns;
    const double rows = params.rows;
    require(params.columns >= 1 && params.rows >= 1, "bricks: columns and rows must be 1 or more");
    require(params.mortar >= 0.0f && params.mortar * std::max(columns, rows) < 1.0,
            "bricks: mortar must be 0 or more and less than a brick side");
    require(params.row_offset >= 0.0f && params.row_offset <= 1.0f,
            "bricks: row_offset must be 0 to 1");
    require(params.row_offset == 0.0f || params.rows % 2 == 0,
            "bricks: rows must be even if row_offset is not 0");
    require(std::isfinite(params.bevel) && params.bevel >= 0.0f,
            "bricks: bevel must be finite and 0 or more");
    require(params.variation >= 0.0f && params.variation <= 1.0f,
            "bricks: variation must be 0 to 1");

    Image out(size, 1);
    for (int y = 0; y < size; ++y) {
        const double v = (y + 0.5) / size * rows;
        const double row = std::floor(v);
        const bool odd = static_cast<int>(row) % 2 != 0;
        const double edge_y = std::min(v - row, row + 1.0 - v) / rows;
        for (int x = 0; x < size; ++x) {
            // The shift adds columns, so u is not negative.
            const double u = (x + 0.5) / size * columns + (odd ? columns - params.row_offset : 0.0);
            const double cell = std::floor(u);
            const double edge_x = std::min(u - cell, cell + 1.0 - u) / columns;
            const double depth = std::min(edge_x, edge_y) - params.mortar / 2.0;
            if (depth < 0.0) {
                continue;  // Mortar. The image starts at 0.
            }
            const double slope = depth < params.bevel ? depth / params.bevel : 1.0;
            // Value noise at a lattice point is the random value of that point.
            const double column = cell < columns ? cell : cell - columns;
            const double random =
                value_noise(static_cast<float>(column), static_cast<float>(row), seed);
            out.at(x, y, 0) = static_cast<float>(slope * (1.0 - params.variation * random));
        }
    }
    return out;
}

Image cells(const CellsParams& params, std::uint64_t seed, int size) {
    require(params.mode == CellsMode::distance || params.mode == CellsMode::border ||
                params.mode == CellsMode::value,
            "cells: unknown mode");
    require(params.count >= 1, "cells: count must be 1 or more");

    Image out(size, 1);
    const std::uint32_t period = static_cast<std::uint32_t>(params.count);
    for (int j = 0; j < size; ++j) {
        const float y = static_cast<float>((j + 0.5) / size * params.count);
        for (int i = 0; i < size; ++i) {
            const float x = static_cast<float>((i + 0.5) / size * params.count);
            if (params.mode == CellsMode::distance) {
                out.at(i, j, 0) = worley_noise(x, y, seed, period);
                continue;
            }
            const WorleyCell cell = worley_cell(x, y, seed, period);
            out.at(i, j, 0) = params.mode == CellsMode::border ? std::min(cell.f2 - cell.f1, 1.0f)
                                                               : cell.value;
        }
    }
    return out;
}
