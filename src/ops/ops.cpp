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
