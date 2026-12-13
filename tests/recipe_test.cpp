#include "check.hpp"
#include "graph/graph.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

// Mean change between column a and column b, or between row a and row b.
double change(const Image& image, int a, int b, bool columns) {
    double sum = 0.0;
    for (int i = 0; i < image.size(); ++i) {
        for (int c = 0; c < image.channels(); ++c) {
            const double first = columns ? image.at(a, i, c) : image.at(i, a, c);
            const double second = columns ? image.at(b, i, c) : image.at(i, b, c);
            sum += std::fabs(first - second);
        }
    }
    return sum / (image.size() * image.channels());
}

// The change across the border must not be above the largest change inside.
bool tiles(const Image& image, bool columns) {
    double inside = 0.0;
    for (int i = 1; i < image.size(); ++i) {
        inside = std::max(inside, change(image, i - 1, i, columns));
    }
    return change(image, image.size() - 1, 0, columns) <= inside;
}

void test_recipe(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const Recipe recipe = read_recipe(text, operators());
    // Each recipe has a color output and a normal map. The color of a terrain is the biome map.
    CHECK(recipe.outputs.count("albedo") + recipe.outputs.count("biome") == 1);
    CHECK(recipe.outputs.count("normal") == 1);
    evaluate(recipe, 42, 1);

    const auto small = evaluate(recipe, 42, 64);
    const auto again = evaluate(recipe, 42, 64);
    for (const auto& [name, image] : small) {
        CHECK(image->data() == again.at(name)->data());
    }

    // At size 64 the fine detail can hide a seam.
    const auto images = evaluate(recipe, 42, 256);
    for (const auto& [name, output] : images) {
        std::printf("  %s\n", name.c_str());
        std::fflush(stdout);
        const Image& image = *output;
        CHECK(tiles(image, true));
        CHECK(tiles(image, false));
        CHECK(image.channels() == (name == "height" ? 1 : 3));
        bool constant = true;
        for (int y = 0; y < image.size(); ++y) {
            for (int x = 0; x < image.size(); ++x) {
                constant = constant && to_byte(image.at(x, y, 0)) == to_byte(image.at(0, 0, 0));
            }
        }
        CHECK(!constant);
    }
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(argv[1])) {
        if (entry.path().extension() == ".json") {
            // This line shows which recipe failed.
            std::printf("%s\n", entry.path().string().c_str());
            std::fflush(stdout);
            test_recipe(entry.path());
            ++count;
        }
    }
    CHECK(count > 0);
}
