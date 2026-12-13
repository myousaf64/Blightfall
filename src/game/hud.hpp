#pragma once

#include "game/world.hpp"

#define GL_GLEXT_PROTOTYPES
#include <SDL_opengl.h>

// Draws flat rectangles above the 3D view. Needs an OpenGL 3.3 context.
class Hud {
public:
    Hud();  // Throws std::runtime_error if a shader does not compile or link.

    // Draws the crosshair, the health, the nests, the damage flash, and the win or lose screen.
    void draw(const World& world, int width, int height) const;

private:
    GLuint program_;
    GLuint vertex_array_;
};
