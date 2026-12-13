#pragma once

#include "game/hud.hpp"
#include "game/textures.hpp"
#include "game/world.hpp"

// Throws std::runtime_error with the log of the driver.
GLuint link_program(const char* vertex_source, const char* fragment_source);

// Draws the world. Needs an OpenGL 3.3 context. The resources live as long as the context.
class Renderer {
public:
    // Throws std::runtime_error if a shader does not compile or link.
    explicit Renderer(const Materials& materials);

    // Draws the view of the player and the HUD into the current framebuffer. The time is in
    // seconds. It moves the nests and the creatures.
    void draw(const World& world, float time, int width, int height) const;

private:
    struct Mesh {
        GLuint vertex_array;
        GLsizei vertices;
    };

    Materials materials_;
    GLuint program_;
    std::array<Mesh, kMaterialCount> arena_;  // One mesh for each material. A mesh can be empty.
    Mesh nest_, creature_, eyes_, gun_, box_;
    Hud hud_;
};
