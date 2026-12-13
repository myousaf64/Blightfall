#include "game/textures.hpp"

#include <cerrno>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

constexpr std::uint64_t kSeed = 42;

static std::string recipe_path(int id) {
    static const char* const names[kMaterialCount] = {"brick_wall", "stone", "rust_metal",
                                                      "blighted_flesh"};
    return std::string("recipes/") + names[id] + ".json";
}

std::array<Recipe, kMaterialCount> read_material_recipes() {
    std::array<Recipe, kMaterialCount> recipes;
    for (int id = 0; id < kMaterialCount; ++id) {
        const std::string path = recipe_path(id);
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            throw std::runtime_error(path + ": " + std::strerror(errno));
        }
        const std::string text{std::istreambuf_iterator<char>(file), {}};
        try {
            recipes[id] = read_recipe(text, operators());
        } catch (const std::exception& error) {
            throw std::runtime_error(path + ": " + error.what());
        }
        for (const char* output : {"albedo", "normal"}) {
            if (recipes[id].outputs.count(output) == 0) {
                throw std::runtime_error(path + ": the recipe has no output '" + output + "'");
            }
        }
    }
    return recipes;
}

static GLuint upload(const Image& image, GLint format) {
    if (image.channels() != 3) {
        throw std::runtime_error("a material image must have 3 channels");
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(image.data().size());
    for (const float value : image.data()) {
        bytes.push_back(to_byte(value));
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, format, image.size(), image.size(), 0, GL_RGB, GL_UNSIGNED_BYTE,
                 bytes.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return texture;
}

Material load_material(const Recipe& recipe, int id) {
    try {
        const auto images = evaluate(recipe, kSeed, kTextureSize);
        const GLuint albedo = upload(*images.at("albedo"), GL_SRGB8_ALPHA8);
        const GLuint normal = upload(*images.at("normal"), GL_RGB8);
        return {albedo, normal};
    } catch (const std::exception& error) {
        throw std::runtime_error(recipe_path(id) + ": " + error.what());
    }
}
