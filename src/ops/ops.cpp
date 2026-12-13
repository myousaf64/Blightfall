#include "ops/ops.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

static void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::invalid_argument(message);
    }
}

// Exact at t = 0 and at t = 1.
static double lerp(double a, double b, double t) { return a * (1.0 - t) + b * t; }

static double apply(BlendMode mode, double base, double top) {
    switch (mode) {
        case BlendMode::mix: return top;
        case BlendMode::add: return base + top;
        case BlendMode::multiply: return base * top;
        case BlendMode::screen: return base + top - base * top;
    }
    throw std::invalid_argument("blend: unknown mode");
}

Image blend(const Image& base, const Image& top, const BlendParams& params, const Image* mask) {
    const int size = base.size();
    require(top.size() == size, "blend: base size " + std::to_string(size) +
                                    " differs from top size " + std::to_string(top.size()));
    require(top.channels() == base.channels(),
            "blend: base has " + std::to_string(base.channels()) + " channels, top has " +
                std::to_string(top.channels()));
    require(mask == nullptr || mask->size() == size, "blend: mask size differs from base size");
    require(mask == nullptr || mask->channels() == 1, "blend: mask must have 1 channel");
    require(params.amount >= 0.0f && params.amount <= 1.0f, "blend: amount must be 0 to 1");

    Image out(size, base.channels());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double cover = mask == nullptr ? 1.0 : std::clamp(mask->at(x, y, 0), 0.0f, 1.0f);
            for (int c = 0; c < base.channels(); ++c) {
                const double a = base.at(x, y, c);
                const double b = apply(params.mode, a, top.at(x, y, c));
                out.at(x, y, c) = static_cast<float>(lerp(a, b, params.amount * cover));
            }
        }
    }
    return out;
}

// One box pass over a line that wraps. The box is 2 * half pixels wide, half >= 0.5. It covers
// the pixel at each end in part. Prefix sums make the cost independent of the width.
static void box_pass(std::vector<double>& line, double half) {
    const double whole = std::floor(half - 0.5);
    const double part = half - 0.5 - whole;
    const std::size_t size = line.size();
    const std::size_t reach = static_cast<std::size_t>(whole) + 1;  // At most size.

    std::vector<double> wrapped(size + 2 * reach);
    std::vector<double> sums(wrapped.size() + 1);
    for (std::size_t i = 0; i < wrapped.size(); ++i) {
        wrapped[i] = line[(i + size - reach) % size];
        sums[i + 1] = sums[i] + wrapped[i];
    }
    for (std::size_t i = 0; i < size; ++i) {
        const std::size_t last = i + 2 * reach;
        const double ends = wrapped[i] + wrapped[last];
        line[i] = (sums[last] - sums[i + 1] + ends * part) / (2.0 * half);
    }
}

Image blur(const Image& input, const BlurParams& params) {
    require(std::isfinite(params.radius) && params.radius >= 0.0f,
            "blur: radius must be finite and 0 or more");
    const int size = input.size();
    const double half = std::min<double>(params.radius, 0.5) * size;
    if (half <= 0.5) {
        return input;  // Prefix sums would lose the low bits of small pixels.
    }

    Image out = input;
    std::vector<double> line(static_cast<std::size_t>(size));
    for (const bool rows : {true, false}) {
        for (int c = 0; c < input.channels(); ++c) {
            for (int i = 0; i < size; ++i) {
                const auto pixel = [&](int j) -> float& {
                    return rows ? out.at(j, i, c) : out.at(i, j, c);
                };
                for (int j = 0; j < size; ++j) line[static_cast<std::size_t>(j)] = pixel(j);
                for (int pass = 0; pass < 3; ++pass) box_pass(line, half);
                for (int j = 0; j < size; ++j) {
                    pixel(j) = static_cast<float>(line[static_cast<std::size_t>(j)]);
                }
            }
        }
    }
    return out;
}

Image color_ramp(const Image& input, const ColorRampParams& params) {
    const std::vector<ColorStop>& stops = params.stops;
    require(input.channels() == 1, "color_ramp: input must have 1 channel, got " +
                                       std::to_string(input.channels()));
    require(stops.size() >= 2, "color_ramp: needs 2 or more stops");
    float previous = 0.0f;
    for (const ColorStop& stop : stops) {
        require(stop.position >= 0.0f && stop.position <= 1.0f,
                "color_ramp: stop position must be 0 to 1");
        require(stop.position >= previous, "color_ramp: stops must be in ascending order");
        for (const float value : stop.color) {
            require(std::isfinite(value), "color_ramp: stop color must be finite");
        }
        previous = stop.position;
    }

    Image out(input.size(), 3);
    for (int y = 0; y < input.size(); ++y) {
        for (int x = 0; x < input.size(); ++x) {
            const float value = input.at(x, y, 0);
            // The first stop above the value. NaN gives the end.
            const auto above = std::upper_bound(
                stops.begin(), stops.end(), value,
                [](float v, const ColorStop& stop) { return v < stop.position; });
            const ColorStop& high = above == stops.end() ? stops.back() : *above;
            const ColorStop& low = above == stops.begin() ? high : *(above - 1);
            double t = 0.0;
            if (above != stops.begin() && above != stops.end()) {
                t = (double{value} - low.position) / (double{high.position} - low.position);
            }
            for (int c = 0; c < 3; ++c) {
                const std::size_t i = static_cast<std::size_t>(c);
                out.at(x, y, c) = static_cast<float>(lerp(low.color[i], high.color[i], t));
            }
        }
    }
    return out;
}

namespace {

// The 2 input pixels on one axis and the weight of the second one.
struct Sample {
    int first;
    int second;
    double weight;
};

}  // namespace

// The whole turns go away before the conversion to int, so each offset is safe.
static Sample sample_at(int pixel, float offset, float amount, int size) {
    double move = (double{offset} - 0.5) * amount;
    move = std::isfinite(move) ? move - std::floor(move) : 0.0;  // 0 to 1.
    const double position = pixel + move * size;
    const double whole = std::floor(position);
    const int first = static_cast<int>(whole) % size;
    return {first, (first + 1) % size, position - whole};
}

Image warp(const Image& input, const Image& offset_x, const Image& offset_y,
           const WarpParams& params) {
    const int size = input.size();
    for (const Image* offset : {&offset_x, &offset_y}) {
        require(offset->size() == size, "warp: offset size differs from input size");
        require(offset->channels() == 1, "warp: offset must have 1 channel");
    }
    require(std::isfinite(params.amount), "warp: amount must be finite");

    // A weight of 0 keeps the bits of a, also next to infinity or for a negative zero.
    const auto mix = [](double a, double b, double t) { return t == 0.0 ? a : lerp(a, b, t); };
    Image out(size, input.channels());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Sample u = sample_at(x, offset_x.at(x, y, 0), params.amount, size);
            const Sample v = sample_at(y, offset_y.at(x, y, 0), params.amount, size);
            for (int c = 0; c < input.channels(); ++c) {
                const auto row = [&](int j) {
                    return mix(input.at(u.first, j, c), input.at(u.second, j, c), u.weight);
                };
                out.at(x, y, c) = static_cast<float>(mix(row(v.first), row(v.second), v.weight));
            }
        }
    }
    return out;
}

Image normal_from_height(const Image& height, const NormalParams& params) {
    require(height.channels() == 1, "normal_from_height: height must have 1 channel, got " +
                                        std::to_string(height.channels()));
    require(std::isfinite(params.strength), "normal_from_height: strength must be finite");

    const int size = height.size();
    const double scale = 0.5 * size * params.strength;  // The 2 pixels are 2 / size apart.
    const auto slope = [scale](float before, float after) {
        const double value = (double{after} - before) * scale;
        return std::isfinite(value) ? value : 0.0;
    };
    Image out(size, 3);
    for (int y = 0; y < size; ++y) {
        const int above = (y + size - 1) % size;
        const int below = (y + 1) % size;
        for (int x = 0; x < size; ++x) {
            const double right =
                slope(height.at((x + size - 1) % size, y, 0), height.at((x + 1) % size, y, 0));
            const double down = slope(height.at(x, above, 0), height.at(x, below, 0));
            const double length = std::sqrt(right * right + down * down + 1.0);
            // The normal is (-right, down, 1), because green points up and rows go down.
            out.at(x, y, 0) = static_cast<float>(0.5 - 0.5 * right / length);
            out.at(x, y, 1) = static_cast<float>(0.5 + 0.5 * down / length);
            out.at(x, y, 2) = static_cast<float>(0.5 + 0.5 / length);
        }
    }
    return out;
}
