#include "core/image.hpp"
#include "graph/graph.hpp"

#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

// The whole text must be a decimal number in the range of T.
template <typename T>
static bool parse_number(const char* text, T& value) {
    const char* end = text + std::strlen(text);
    const auto [rest, error] = std::from_chars(text, end, value);
    return error == std::errc() && rest == end;
}

// Reads at most 1 byte more than the limit of parse_json, which then rejects the text.
static std::string read_recipe_file(const char* path) {
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        throw std::runtime_error(std::strerror(errno));
    }
    std::string text((std::size_t{1} << 20) + 1, '\0');
    text.resize(std::fread(text.data(), 1, text.size(), file));
    const int error = std::ferror(file) != 0 ? errno : 0;
    std::fclose(file);
    if (error != 0) {
        throw std::runtime_error(std::strerror(error));
    }
    return text;
}

static int render(const char* recipe_path, std::uint64_t seed, int size) {
    std::string subject = recipe_path;  // The path that an error message starts with.
    try {
        const Recipe recipe = read_recipe(read_recipe_file(recipe_path), operators());
        const auto images = evaluate(recipe, seed, size);

        subject = "out";
        std::filesystem::create_directory("out");
        const std::string prefix = "out/" + std::filesystem::path(recipe_path).stem().string() +
                                   "_" + std::to_string(seed) + "_" + std::to_string(size) + "_";
        for (const auto& [name, image] : images) {
            subject = prefix + name + ".png";
            if (!write_png(*image, subject)) {
                throw std::runtime_error("cannot write the file");
            }
            std::puts(subject.c_str());
        }
        subject = "stdout";
        if (std::fflush(stdout) != 0 || std::ferror(stdout) != 0) {
            throw std::runtime_error("cannot write the output paths");
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s: %s\n", subject.c_str(), error.what());
        return 1;
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts("blightgen 0.1.0");
        return 0;
    }
    std::uint64_t seed = 0;
    int size = 0;
    if (argc == 4 && parse_number(argv[2], seed) && parse_number(argv[3], size) && size >= 1 &&
        size <= Image::kMaxSize) {
        return render(argv[1], seed, size);
    }
    std::fputs("usage: blightgen <recipe.json> <seed> <size>\n"
               "       blightgen --version\n"
               "seed: a whole number from 0 to 18446744073709551615\n"
               "size: a whole number from 1 to 8192\n",
               stderr);
    return 2;
}
