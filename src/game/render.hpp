#pragma once

#include "game/textures.hpp"
#include "game/world.hpp"

// Draws the world. Needs an OpenGL 3.3 context. The resources live as long as the context.
class Renderer {
public:
    // Throws std::runtime_error if a shader does not compile or link.
    explicit Renderer(const Materials& materials);

    // Draws the view of the player into the current framebuffer.
    void draw(const World& world, int width, int height) const;

private:
    struct Mesh {
        GLuint vertex_array;
        GLsizei vertices;
    };

    Materials materials_;
    GLuint program_;
    std::array<Mesh, kMaterialCount> arena_;  // One mesh for each material. A mesh can be empty.
};
