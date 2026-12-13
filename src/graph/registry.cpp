#include "graph/graph.hpp"
#include "noise/noise.hpp"
#include "ops/ops.hpp"
#include "ops/terrain.hpp"

#include <algorithm>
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

float to_float(const Json& json, const std::string& name, int low, int high) {
    const double* value = std::get_if<double>(&json.data);
    if (value == nullptr || !(*value >= low && *value <= high)) {
        throw JsonError(json.line, json.column,
                        "\"" + name + "\" must be a number from " + std::to_string(low) + " to " +
                            std::to_string(high));
    }
    return static_cast<float>(*value);
}

float read_float(const Json& params, const std::string& name, int low, int high, float fallback) {
    const Json* json = params.find(name);
    return json == nullptr ? fallback : to_float(*json, name, low, high);
}

// The names are in the order of the enum.
template <typename Enum>
Enum read_mode(const Json& params, const std::vector<std::string>& names, Enum fallback) {
    const Json* json = params.find("mode");
    if (json == nullptr) {
        return fallback;
    }
    const auto name = std::find(names.begin(), names.end(), json->as_string());
    if (name == names.end()) {
        std::string list;
        for (const std::string& known : names) {
            list += (list.empty() ? "" : ", ") + known;
        }
        throw JsonError(json->line, json->column, "\"mode\" must be one of: " + list);
    }
    return static_cast<Enum>(name - names.begin());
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

Image run_blend(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t, int) {
    BlendParams params;
    params.mode = read_mode(json, {"mix", "add", "multiply", "screen"}, params.mode);
    params.amount = read_float(json, "amount", 0, 1, params.amount);
    return blend(*in[0], *in[1], params, in.size() > 2 ? in[2].get() : nullptr);
}

Image run_blur(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t, int) {
    BlurParams params;
    params.radius = read_float(json, "radius", 0, 1, params.radius);
    return blur(*in[0], params);
}

Image run_color_ramp(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t, int) {
    ColorRampParams params;
    if (const Json* stops = json.find("stops")) {
        if (stops->as_array().size() > 256) {
            throw JsonError(stops->line, stops->column, "\"stops\" must have 2 to 256 entries");
        }
        for (const Json& stop : stops->as_array()) {
            const Json::Array* values = std::get_if<Json::Array>(&stop.data);
            if (values == nullptr || values->size() != 4) {
                throw JsonError(stop.line, stop.column,
                                "each entry of \"stops\" must be [position, r, g, b]");
            }
            const auto number = [&](std::size_t i) {
                return to_float((*values)[i], "stops", 0, 1);
            };
            params.stops.push_back({number(0), {number(1), number(2), number(3)}});
        }
    }
    return color_ramp(*in[0], params);  // Rejects fewer than 2 stops.
}

Image run_bricks(const std::vector<ImagePtr>&, const Json& json, std::uint64_t seed, int size) {
    BricksParams params;
    params.columns = read_int(json, "columns", 1, 1024, params.columns);
    params.rows = read_int(json, "rows", 1, 1024, params.rows);
    params.mortar = read_float(json, "mortar", 0, 1, params.mortar);
    params.row_offset = read_float(json, "row_offset", 0, 1, params.row_offset);
    params.bevel = read_float(json, "bevel", 0, 1, params.bevel);
    params.variation = read_float(json, "variation", 0, 1, params.variation);
    return bricks(params, seed, size);
}

Image run_cells(const std::vector<ImagePtr>&, const Json& json, std::uint64_t seed, int size) {
    CellsParams params;
    params.mode = read_mode(json, {"distance", "border", "value"}, params.mode);
    params.count = read_int(json, "count", 1, 1024, params.count);
    return cells(params, seed, size);
}

Image run_warp(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t, int) {
    WarpParams params;
    params.amount = read_float(json, "amount", -10, 10, params.amount);
    return warp(*in[0], *in[1], *in[2], params);
}

Image run_normal(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t, int) {
    NormalParams params;
    params.strength = read_float(json, "strength", -10, 10, params.strength);
    return normal_from_height(*in[0], params);
}

Image run_heightmap(const std::vector<ImagePtr>&, const Json& json, std::uint64_t seed, int size) {
    HeightmapParams params;
    params.scale = read_int(json, "scale", 1, 1024, params.scale);
    params.octaves = read_int(json, "octaves", 1, 8, params.octaves);  // As in run_noise.
    params.warp = read_float(json, "warp", 0, 16, params.warp);
    return heightmap(params, seed, size);
}

Image run_erode(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t seed, int) {
    ErodeParams params;
    params.density = read_float(json, "density", 0, 1, params.density);
    params.radius = read_int(json, "radius", 0, 16, params.radius);
    params.lifetime = read_int(json, "lifetime", 1, 1024, params.lifetime);
    params.inertia = read_float(json, "inertia", 0, 1, params.inertia);
    params.capacity = read_float(json, "capacity", 0, 1024, params.capacity);
    params.erosion = read_float(json, "erosion", 0, 1, params.erosion);
    params.deposition = read_float(json, "deposition", 0, 1, params.deposition);
    params.evaporation = read_float(json, "evaporation", 0, 1, params.evaporation);
    return erode(*in[0], params, seed);
}

Image run_biomes(const std::vector<ImagePtr>& in, const Json& json, std::uint64_t seed, int) {
    BiomesParams params;
    params.deep_water = read_float(json, "deep_water", 0, 1, params.deep_water);
    params.shallow_water = read_float(json, "shallow_water", 0, 1, params.shallow_water);
    params.sand = read_float(json, "sand", 0, 1, params.sand);
    params.rock = read_float(json, "rock", 0, 1, params.rock);
    params.snow = read_float(json, "snow", 0, 1, params.snow);
    params.rock_slope = read_float(json, "rock_slope", 0, 1024, params.rock_slope);
    params.forest = read_float(json, "forest", 0, 1, params.forest);
    params.moisture_scale = read_int(json, "moisture_scale", 1, 1024, params.moisture_scale);
    return biomes(*in[0], params, seed);  // Rejects height limits that are not in order.
}

}  // namespace

const std::vector<Operator>& operators() {
    const Param scale{"scale", ParamType::number};
    const Param octaves{"octaves", ParamType::number};
    const Param mode{"mode", ParamType::string};
    const Param amount{"amount", ParamType::number};
    const Param strength{"strength", ParamType::number};
    static const std::vector<Operator> table = {
        {"value_noise", 0, 0, {scale}, run_noise<value>},
        {"perlin_noise", 0, 0, {scale}, run_noise<perlin>},
        {"simplex_noise", 0, 0, {scale}, run_noise<simplex>},
        {"worley_noise", 0, 0, {scale}, run_noise<worley>},
        {"fbm_noise", 0, 0, {scale, octaves}, run_noise<fbm>},
        {"ridged_noise", 0, 0, {scale, octaves}, run_noise<ridged>},
        {"warp_noise", 0, 0, {scale, octaves, strength}, run_noise<domain_warp>},
        {"blend", 2, 3, {mode, amount}, run_blend},
        {"blur", 1, 1, {{"radius", ParamType::number}}, run_blur},
        {"color_ramp", 1, 1, {{"stops", ParamType::array}}, run_color_ramp},
        {"bricks", 0, 0,
         {{"columns", ParamType::number}, {"rows", ParamType::number},
          {"mortar", ParamType::number}, {"row_offset", ParamType::number},
          {"bevel", ParamType::number}, {"variation", ParamType::number}},
         run_bricks},
        {"cells", 0, 0, {mode, {"count", ParamType::number}}, run_cells},
        {"warp", 3, 3, {amount}, run_warp},
        {"normal", 1, 1, {strength}, run_normal},
        {"heightmap", 0, 0, {scale, octaves, {"warp", ParamType::number}}, run_heightmap},
        {"erode", 1, 1,
         {{"density", ParamType::number}, {"radius", ParamType::number},
          {"lifetime", ParamType::number}, {"inertia", ParamType::number},
          {"capacity", ParamType::number}, {"erosion", ParamType::number},
          {"deposition", ParamType::number}, {"evaporation", ParamType::number}},
         run_erode},
        {"biomes", 1, 1,
         {{"deep_water", ParamType::number}, {"shallow_water", ParamType::number},
          {"sand", ParamType::number}, {"rock", ParamType::number},
          {"snow", ParamType::number}, {"rock_slope", ParamType::number},
          {"forest", ParamType::number}, {"moisture_scale", ParamType::number}},
         run_biomes},
    };
    return table;
}
