#include "check.hpp"
#include "graph/graph.hpp"
#include "noise/noise.hpp"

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

std::string error_of(const std::string& node) {
    try {
        run({node}, 4);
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

void test_table() {
    std::set<std::string> names;
    for (const Operator& op : operators()) {
        CHECK(names.insert(op.name).second);
        std::set<std::string> params;
        for (const Param& param : op.params) CHECK(params.insert(param.name).second);
    }
    CHECK(names.size() == kNoises.size());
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
    test_noise_errors();
}
