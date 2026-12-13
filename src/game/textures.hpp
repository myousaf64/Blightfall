#pragma once

#include "graph/graph.hpp"

#define GL_GLEXT_PROTOTYPES
#include <SDL_opengl.h>

#include <array>

constexpr int kTextureSize = 512;

// The index of a material in the arrays below.
enum MaterialId { kBrickWall, kStone, kRustMetal, kBlightedFlesh, kMaterialCount };

// OpenGL texture names. The first image row is at v = 0.
struct Material {
    GLuint albedo;  // sRGB, so a shader reads linear values.
    GLuint normal;  // Linear. A shader must change 0..1 to -1..1.
};

using Materials = std::array<Material, kMaterialCount>;

// Reads and checks the recipes in the folder recipes/ of the current directory. Needs no OpenGL
// context. Throws std::runtime_error with the path if a recipe is missing or bad.
std::array<Recipe, kMaterialCount> read_material_recipes();

// Renders one recipe and uploads it. Needs an OpenGL context. Throws std::runtime_error.
Material load_material(const Recipe& recipe, int id);
