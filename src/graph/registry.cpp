#include "graph/graph.hpp"
#include "noise/noise.hpp"

#include <cmath>

namespace {

// The functions below return the fallback if the recipe does not set the parameter.
// The range checks run before the casts, because a cast of a value out of range is undefined.

int read_int(const Json& params, const std::string& name, int low, int high, int fallback) {
    const Json* json = params.find(name);
    if (json == nullptr) {
        return fallback;
    }
    const double value = json->as_number();
    if (!(value >= low && value <= high && std::floor(value) == value)) {
        throw JsonError(json->line, json->column,
                        "\"" + name + "\" must be a whole number from " + std::to_string(low) +
                            " to " + std::to_string(high));
    }
    return static_cast<int>(value);
}

float read_float(const Json& params, const std::string& name, int low, int high, float fallback) {
    const Json* json = params.find(name);
    if (json == nullptr) {
        return fallback;
    }
    const double value = json->as_number();
    if (!(value >= low && value <= high)) {
        throw JsonError(json->line, json->column,
                        "\"" + name + "\" must be a number from " + std::to_string(low) + " to " +
                            std::to_string(high));
    }
    return static_cast<float>(value);
}

struct NoiseParams {
    int scale = 8;  // Noise cells per tile side. Also the period, so the noise tiles.
    int octaves = 5;
    float strength = 1.0f;
};

using Noise = float (*)(float x, float y, std::uint64_t seed, const NoiseParams& params);

// The recipe validation rejects a parameter that the noise does not have.
template <Noise noise>
Image run_noise(const std::vector<ImagePtr>&, const Json& json, std::uint64_t seed, int size) {
    NoiseParams params;
    params.scale = read_int(json, "scale", 1, 1024, params.scale);
    // More octaves cost more time. A large image with warp noise already takes many seconds.
    params.octaves = read_int(json, "octaves", 1, 8, params.octaves);
    params.strength = read_float(json, "strength", 0, 16, params.strength);

    Image out(size, 1);
    for (int y = 0; y < size; ++y) {
        const float v = static_cast<float>((y + 0.5) / size * params.scale);
        for (int x = 0; x < size; ++x) {
            const float u = static_cast<float>((x + 0.5) / size * params.scale);
            out.at(x, y, 0) = noise(u, v, seed, params);
        }
    }
    return out;
}

std::uint32_t period(const NoiseParams& p) { return static_cast<std::uint32_t>(p.scale); }

float value(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return value_noise(x, y, seed, period(p));
}

float perlin(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return perlin_noise(x, y, seed, period(p));
}

float simplex(float x, float y, std::uint64_t seed, const NoiseParams&) {
    return simplex_noise(x, y, seed);
}

float worley(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return worley_noise(x, y, seed, period(p));
}

float fbm(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return fbm_noise(x, y, seed, period(p), p.octaves);
}

float ridged(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return ridged_noise(x, y, seed, period(p), p.octaves);
}

float domain_warp(float x, float y, std::uint64_t seed, const NoiseParams& p) {
    return warp_noise(x, y, seed, period(p), p.octaves, p.strength);
}

}  // namespace

const std::vector<Operator>& operators() {
    const Param scale{"scale", ParamType::number};
    const Param octaves{"octaves", ParamType::number};
    const Param strength{"strength", ParamType::number};
    static const std::vector<Operator> table = {
        {"value_noise", 0, 0, {scale}, run_noise<value>},
        {"perlin_noise", 0, 0, {scale}, run_noise<perlin>},
        {"simplex_noise", 0, 0, {scale}, run_noise<simplex>},
        {"worley_noise", 0, 0, {scale}, run_noise<worley>},
        {"fbm_noise", 0, 0, {scale, octaves}, run_noise<fbm>},
        {"ridged_noise", 0, 0, {scale, octaves}, run_noise<ridged>},
        {"warp_noise", 0, 0, {scale, octaves, strength}, run_noise<domain_warp>},
    };
    return table;
}
