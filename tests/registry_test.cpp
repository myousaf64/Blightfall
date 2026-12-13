#include "check.hpp"
#include "graph/graph.hpp"
#include "noise/noise.hpp"
#include "ops/ops.hpp"
#include "ops/terrain.hpp"

#include <cstring>
#include <set>
#include <stdexcept>

namespace {

// Runs one node for each entry of nodes. The output names are the operator names.
std::map<std::string, ImagePtr> run(const std::vector<std::string>& nodes, int size) {
    std::string text;
    std::string outputs;
    for (const std::string& node : nodes) {
        const std::string op = node.substr(0, node.find('"'));
        text += (text.empty() ? "" : ",\n") + ("{\"id\":\"" + op) + "\",\"op\":\"" + node + "}";
        outputs += (outputs.empty() ? "\"" : ",\"") + op + "\":\"" + op + "\"";
    }
    const std::string recipe = "{\"nodes\":[" + text + "],\n\"outputs\":{" + outputs + "}}";
    return evaluate(read_recipe(recipe, operators()), 42, size);
}

// first: an optional node on line 1. It moves the tested node to line 2.
std::string error_of(const std::string& node, const std::string& first = "") {
    try {
        run(first.empty() ? std::vector<std::string>{node} : std::vector<std::string>{first, node},
            4);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "no error";
}

std::uint64_t checksum(const std::map<std::string, ImagePtr>& images) {
    std::uint64_t hash = 0xcbf29ce484222325u;
    for (const auto& output : images) {
        for (const float value : output.second->data()) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof bits);
            hash = (hash ^ bits) * 0x100000001b3u;
        }
    }
    return hash;
}

const std::vector<std::string> kNoises = {
    R"(value_noise","params":{"scale":4})",
    R"(perlin_noise","params":{"scale":4})",
    R"(simplex_noise","params":{"scale":4})",
    R"(worley_noise","params":{"scale":4})",
    R"(fbm_noise","params":{"scale":4,"octaves":3})",
    R"(ridged_noise","params":{"scale":4,"octaves":3})",
    R"(warp_noise","params":{"scale":4,"octaves":3,"strength":0.5})",
};

// The default parameters and other parameters. color_ramp has no default stops.
const std::string kStops = R"("stops":[[0,0,0.5,1],[0.5,1,0.25,0],[1,0,0,0.75]])";
const std::vector<std::string> kDefaults = {
    R"(blend","in":["value_noise","fbm_noise"])",
    R"(blur","in":["value_noise"])",
    R"(color_ramp","in":["value_noise"],"params":{)" + kStops + "}",
    R"(bricks")",
    R"(cells")",
    R"(warp","in":["value_noise","fbm_noise","worley_noise"])",
    R"(normal","in":["value_noise"])",
};
const std::vector<std::string> kOthers = {
    R"(blend","in":["value_noise","fbm_noise","worley_noise"],)"
    R"("params":{"mode":"screen","amount":0.75})",
    R"(blur","in":["value_noise"],"params":{"radius":0.125})",
    R"(color_ramp","in":["fbm_noise"],"params":{)" + kStops + "}",
    R"(bricks","params":{"columns":3,"rows":4,"mortar":0.125,"row_offset":0.25,)"
    R"("bevel":0.0625,"variation":0.5})",
    R"(cells","params":{"mode":"border","count":3})",
    R"(warp","in":["value_noise","fbm_noise","worley_noise"],"params":{"amount":-0.5})",
    R"(normal","in":["value_noise"],"params":{"strength":-0.5})",
};

const std::vector<std::string> kTerrain = {
    R"(heightmap")",
    R"(erode","in":["heightmap"])",
    R"(biomes","in":["erode"])",
};

std::vector<std::string> with_noises(const std::vector<std::string>& nodes) {
    std::vector<std::string> all = kNoises;
    all.insert(all.end(), nodes.begin(), nodes.end());
    return all;
}

void test_table() {
    std::set<std::string> names;
    for (const Operator& op : operators()) {
        CHECK(names.insert(op.name).second);
        std::set<std::string> params;
        for (const Param& param : op.params) CHECK(params.insert(param.name).second);
    }
    CHECK(names.size() == with_noises(kDefaults).size() + kTerrain.size());
}

void test_noises() {
    for (const auto& output : run(kNoises, 1)) {
        CHECK(output.second->size() == 1 && output.second->channels() == 1);
    }
    const auto images = run(kNoises, 16);
    CHECK(images.size() == kNoises.size());
    CHECK(checksum(images) == 0x02483b5aabca14cdu);

    // One tile to the right and one tile up, the noise must have the same bits as the image.
    // The positions are multiples of 1/8, so they have no rounding error.
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / 4.0f;
            const float v = (static_cast<float>(y) + 0.5f) / 4.0f;
            const float a = u + 4.0f;
            const float b = v - 4.0f;
            const auto pixel = [&](const char* name) { return images.at(name)->at(x, y, 0); };
            const auto seed = [](const char* name) { return node_seed(42, name); };
            CHECK(pixel("value_noise") == value_noise(a, b, seed("value_noise"), 4));
            CHECK(pixel("perlin_noise") == perlin_noise(a, b, seed("perlin_noise"), 4));
            CHECK(pixel("worley_noise") == worley_noise(a, b, seed("worley_noise"), 4));
            CHECK(pixel("fbm_noise") == fbm_noise(a, b, seed("fbm_noise"), 4, 3));
            CHECK(pixel("ridged_noise") == ridged_noise(a, b, seed("ridged_noise"), 4, 3));
            CHECK(pixel("warp_noise") == warp_noise(a, b, seed("warp_noise"), 4, 3, 0.5f));
            // Simplex noise does not tile.
            CHECK(pixel("simplex_noise") == simplex_noise(u, v, seed("simplex_noise")));
        }
    }
}

// The expected values are the defaults in docs/ARCHITECTURE.md.
void test_noise_defaults() {
    const std::vector<std::string> nodes = {
        R"(value_noise")", R"(perlin_noise")", R"(simplex_noise")", R"(worley_noise")",
        R"(fbm_noise")",   R"(ridged_noise")", R"(warp_noise")"};
    const auto images = run(nodes, 16);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / 2.0f;
            const float v = (static_cast<float>(y) + 0.5f) / 2.0f;
            const auto pixel = [&](const char* name) { return images.at(name)->at(x, y, 0); };
            const auto seed = [](const char* name) { return node_seed(42, name); };
            CHECK(pixel("value_noise") == value_noise(u, v, seed("value_noise"), 8));
            CHECK(pixel("perlin_noise") == perlin_noise(u, v, seed("perlin_noise"), 8));
            CHECK(pixel("simplex_noise") == simplex_noise(u, v, seed("simplex_noise")));
            CHECK(pixel("worley_noise") == worley_noise(u, v, seed("worley_noise"), 8));
            CHECK(pixel("fbm_noise") == fbm_noise(u, v, seed("fbm_noise"), 8, 5));
            CHECK(pixel("ridged_noise") == ridged_noise(u, v, seed("ridged_noise"), 8, 5));
            CHECK(pixel("warp_noise") == warp_noise(u, v, seed("warp_noise"), 8, 5, 1.0f));
        }
    }
}

void test_operators() {
    for (const int size : {1, 16}) {
        const auto images = run(with_noises(kDefaults), size);
        const auto others = run(with_noises(kOthers), size);
        const Image& value = *images.at("value_noise");
        const Image& fbm = *images.at("fbm_noise");
        const Image& worley = *images.at("worley_noise");
        const auto same = [](const ImagePtr& image, const Image& expected) {
            return image->channels() == expected.channels() && image->data() == expected.data();
        };
        const std::uint64_t bricks_seed = node_seed(42, "bricks");
        const std::uint64_t cells_seed = node_seed(42, "cells");
        const ColorRampParams ramp{{{0.0f, {0.0f, 0.5f, 1.0f}},
                                    {0.5f, {1.0f, 0.25f, 0.0f}},
                                    {1.0f, {0.0f, 0.0f, 0.75f}}}};
        CHECK(same(images.at("blend"), blend(value, fbm, {})));
        CHECK(same(images.at("blur"), blur(value, {})));
        CHECK(same(images.at("color_ramp"), color_ramp(value, ramp)));
        CHECK(same(images.at("bricks"), bricks({}, bricks_seed, size)));
        CHECK(same(images.at("cells"), cells({}, cells_seed, size)));
        CHECK(same(images.at("warp"), warp(value, fbm, worley, {})));
        CHECK(same(images.at("normal"), normal_from_height(value, {})));

        CHECK(same(others.at("blend"), blend(value, fbm, {BlendMode::screen, 0.75f}, &worley)));
        CHECK(same(others.at("blur"), blur(value, {0.125f})));
        CHECK(same(others.at("color_ramp"), color_ramp(fbm, ramp)));
        CHECK(same(others.at("bricks"),
                   bricks({3, 4, 0.125f, 0.25f, 0.0625f, 0.5f}, bricks_seed, size)));
        CHECK(same(others.at("cells"), cells({CellsMode::border, 3}, cells_seed, size)));
        CHECK(same(others.at("warp"), warp(value, fbm, worley, {-0.5f})));
        CHECK(same(others.at("normal"), normal_from_height(value, {-0.5f})));
        if (size == 16) CHECK(checksum(others) == 0xc69d26a884cc3612u);
    }

    const auto with_mode = [](const std::string& node, const std::string& mode) {
        const std::string op = node.substr(0, node.find('"'));
        return run(with_noises({node + R"(,"params":{"mode":")" + mode + "\"}"}), 4).at(op)->data();
    };
    const auto noises = run(kNoises, 4);
    const std::vector<std::string> blends = {"mix", "add", "multiply", "screen"};
    for (std::size_t i = 0; i < blends.size(); ++i) {
        CHECK(with_mode(kDefaults[0], blends[i]) ==
              blend(*noises.at("value_noise"), *noises.at("fbm_noise"),
                    {static_cast<BlendMode>(i), 1.0f}).data());
    }
    CHECK(with_mode(R"(cells")", "distance") == cells({}, node_seed(42, "cells"), 4).data());
    CHECK(with_mode(R"(cells")", "value") ==
          cells({CellsMode::value, 8}, node_seed(42, "cells"), 4).data());
}

template <typename Params, typename Value>
struct Field {
    const char* name;
    Value Params::*member;
    Value value;
};
template <typename Params, typename Value>
using Fields = std::vector<Field<Params, Value>>;

// Sets one parameter of an operator in the terrain chain. Returns the image of that operator.
Image run_terrain(std::size_t index, const std::string& param, const std::string& value, int size) {
    std::vector<std::string> nodes = kTerrain;
    if (!param.empty()) nodes[index] += ",\"params\":{\"" + param + "\":" + value + "}";
    const std::string op = nodes[index].substr(0, nodes[index].find('"'));
    return *run(nodes, size).at(op);
}

void test_terrain() {
    const std::uint64_t height_seed = node_seed(42, "heightmap");
    const std::uint64_t erode_seed = node_seed(42, "erode");
    const std::uint64_t biomes_seed = node_seed(42, "biomes");
    for (const int size : {1, 32}) {
        const Image height = heightmap({}, height_seed, size);
        const Image worn = erode(height, {}, erode_seed);
        CHECK(run_terrain(0, "", "", size).data() == height.data());
        CHECK(run_terrain(1, "", "", size).data() == worn.data());
        CHECK(run_terrain(2, "", "", size).data() == biomes(worn, {}, biomes_seed).data());
    }

    // One parameter at a time. The output must also differ from the output of the defaults.
    const Image height = heightmap({}, height_seed, 32);
    const Image worn = erode(height, {}, erode_seed);
    const auto check = [](std::size_t index, auto params, const auto& fields, const auto& direct) {
        const Image defaults = direct(params);
        for (const auto& [name, field, value] : fields) {
            auto changed = params;
            changed.*field = value;
            const Image expected = direct(changed);
            CHECK(expected.data() != defaults.data());
            CHECK(run_terrain(index, name, std::to_string(value), 32).data() == expected.data());
        }
    };
    using H = HeightmapParams;
    using E = ErodeParams;
    using B = BiomesParams;
    const auto make = [&](const H& p) { return heightmap(p, height_seed, 32); };
    const auto wear = [&](const E& p) { return erode(height, p, erode_seed); };
    const auto map = [&](const B& p) { return biomes(worn, p, biomes_seed); };
    check(0, H{}, Fields<H, int>{{"scale", &H::scale, 3}, {"octaves", &H::octaves, 2}}, make);
    check(0, H{}, Fields<H, float>{{"warp", &H::warp, 1.5f}}, make);
    check(1, E{}, Fields<E, int>{{"radius", &E::radius, 1}, {"lifetime", &E::lifetime, 9}}, wear);
    check(1, E{},
          Fields<E, float>{{"density", &E::density, 0.5f},
                           {"inertia", &E::inertia, 0.25f},
                           {"capacity", &E::capacity, 3.0f},
                           {"erosion", &E::erosion, 0.5f},
                           {"deposition", &E::deposition, 0.75f},
                           {"evaporation", &E::evaporation, 0.125f}},
          wear);
    check(2, B{}, Fields<B, int>{{"moisture_scale", &B::moisture_scale, 2}}, map);
    check(2, B{},
          Fields<B, float>{{"deep_water", &B::deep_water, 0.4375f},
                           {"shallow_water", &B::shallow_water, 0.40625f},
                           {"sand", &B::sand, 0.5625f},
                           {"rock", &B::rock, 0.5f},
                           {"snow", &B::snow, 0.609375f},
                           {"rock_slope", &B::rock_slope, 1.5f},
                           {"forest", &B::forest, 0.375f}},
          map);
}

void test_terrain_errors() {
    const auto rejects = [](std::size_t index, const std::string& param, const std::string& bad,
                            const std::string& message) {
        try {
            run_terrain(index, param, bad, 4);
        } catch (const std::runtime_error& error) {
            return std::string(error.what()).find("\"" + param + "\" must be a " + message) !=
                   std::string::npos;
        }
        return false;
    };
    const std::string whole = "whole number from ";
    for (const char* bad : {"0", "2.5", "1025"}) {
        CHECK(rejects(0, "scale", bad, whole + "1 to 1024"));
        CHECK(rejects(1, "lifetime", bad, whole + "1 to 1024"));
        CHECK(rejects(2, "moisture_scale", bad, whole + "1 to 1024"));
    }
    for (const char* bad : {"-1", "0.5", "17"}) CHECK(rejects(1, "radius", bad, whole + "0 to 16"));
    CHECK(rejects(0, "octaves", "9", whole + "1 to 8"));
    for (const char* bad : {"-0.1", "1e300"}) {
        CHECK(rejects(0, "warp", bad, "number from 0 to 16"));
        CHECK(rejects(1, "capacity", bad, "number from 0 to 1024"));
        CHECK(rejects(2, "rock_slope", bad, "number from 0 to 1024"));
        for (const char* name : {"density", "inertia", "erosion", "deposition", "evaporation"})
            CHECK(rejects(1, name, bad, "number from 0 to 1"));
        for (const char* name : {"deep_water", "shallow_water", "sand", "rock", "snow", "forest"})
            CHECK(rejects(2, name, bad, "number from 0 to 1"));
    }
    CHECK(error_of(R"(biomes","in":["heightmap"],"params":{"sand":0.9})", R"(heightmap")") ==
          "line 2, column 1: biomes: height limits must be 0 to 1 in ascending order"
          " (node \"biomes\")");
}

void test_operator_errors() {
    const auto ramp = [](const std::string& stops) {
        const std::string error = error_of(
            R"(color_ramp","in":["value_noise"],"params":{"stops":)" + stops + "}",
            R"(value_noise")");
        return error.substr(0, error.find(" (node"));
    };
    const std::string shape = "each entry of \"stops\" must be [position, r, g, b]";
    const std::string range = "\"stops\" must be a number from 0 to 1";
    CHECK(ramp("[]") == "line 2, column 1: color_ramp: needs 2 or more stops");
    CHECK(ramp("[7]") == "line 2, column 78: " + shape);
    CHECK(ramp("[[0,0,0]]") == "line 2, column 78: " + shape);
    CHECK(ramp("[[0,0,0,0,0]]") == "line 2, column 78: " + shape);
    CHECK(ramp("[[0,0,0,\"1\"]]") == "line 2, column 85: " + range);
    CHECK(ramp("[[0,1e300,0,0]]") == "line 2, column 81: " + range);
    CHECK(ramp("[[1,0,0,0],[0,0,0,0]]") ==
          "line 2, column 1: color_ramp: stops must be in ascending order");
    std::string many = "[0,0,0,0]";
    for (int i = 1; i < 256; ++i) many += ",[1,0,0,0]";
    CHECK(ramp("[" + many + "]") == "no error");
    CHECK(ramp("[" + many + ",[1,0,0,0]]") ==
          "line 2, column 77: \"stops\" must have 2 to 256 entries");

    CHECK(error_of(R"(cells","params":{"mode":"Border"})") ==
          "line 1, column 55: \"mode\" must be one of: distance, border, value (node \"cells\")");
    CHECK(error_of(R"(cells","params":{"count":1.5})") ==
          "line 1, column 56: \"count\" must be a whole number from 1 to 1024 (node \"cells\")");
    CHECK(error_of(R"(bricks","params":{"rows":3})") ==
          "line 1, column 11: bricks: rows must be even if row_offset is not 0 (node \"bricks\")");
}

void test_noise_errors() {
    const std::string node = " (node \"fbm_noise\")";
    for (const char* bad : {"0", "-1", "2.5", "1025", "1e300", "-1e300"}) {
        CHECK(error_of(std::string(R"(fbm_noise","params":{"scale":)") + bad + "}") ==
              "line 1, column 64: \"scale\" must be a whole number from 1 to 1024" + node);
    }
    CHECK(error_of(R"(fbm_noise","params":{"octaves":9})") ==
          "line 1, column 66: \"octaves\" must be a whole number from 1 to 8" + node);
    for (const char* bad : {"-0.1", "16.1", "1e300"}) {
        CHECK(error_of(std::string(R"(warp_noise","params":{"strength":)") + bad + "}") ==
              "line 1, column 69: \"strength\" must be a number from 0 to 16"
              " (node \"warp_noise\")");
    }
    CHECK(error_of(R"(fbm_noise","params":{"scale":"4"})") ==
          "line 1, column 64: \"scale\" must be a number" + node);
    // The limits are valid.
    CHECK(error_of(R"(warp_noise","params":{"scale":1024,"octaves":8,"strength":16})") ==
          "no error");
    CHECK(error_of(R"(value_noise","params":{"octaves":2})").find("unknown parameter") !=
          std::string::npos);
}

}  // namespace

int main() {
    test_table();
    test_noises();
    test_noise_defaults();
    test_operators();
    test_noise_errors();
    test_operator_errors();
    test_terrain();
    test_terrain_errors();
}
