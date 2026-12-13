// The game: blightfall [--screenshot <file>]
#define GL_GLEXT_PROTOTYPES
#include "core/image.hpp"

#include <SDL.h>
#include <SDL_opengl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

constexpr double kStep = 1.0 / 60.0;  // Seconds in one logic step.
constexpr double kMaxFrame = 0.25;    // A longer frame slows the game down.
constexpr int kShotSize = 720;

static void check_sdl(bool ok, const char* action) {
    if (!ok) {
        throw std::runtime_error(std::string(action) + ": " + SDL_GetError());
    }
}

static void check_gl(const char* action) {
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        throw std::runtime_error(std::string(action) + ": OpenGL error " + std::to_string(error));
    }
}

// Draws a ceiling color above a floor color.
static void draw(int width, int height) {
    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, width, height / 2);
    glClearColor(0.25f, 0.12f, 0.10f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    check_gl("draw");
}

// Draws into a framebuffer object, so the window manager and the display have no effect.
static void screenshot(const char* path) {
    GLuint framebuffer = 0;
    GLuint buffers[2] = {};
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glGenRenderbuffers(2, buffers);
    glBindRenderbuffer(GL_RENDERBUFFER, buffers[0]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, kShotSize, kShotSize);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers[0]);
    glBindRenderbuffer(GL_RENDERBUFFER, buffers[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kShotSize, kShotSize);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("screenshot: the framebuffer is not complete");
    }
    draw(kShotSize, kShotSize);

    Image image(kShotSize, 3);
    for (int y = 0; y < kShotSize; ++y) {  // OpenGL starts at the bottom row, a PNG at the top.
        glReadPixels(0, kShotSize - 1 - y, kShotSize, 1, GL_RGB, GL_FLOAT, &image.at(0, y, 0));
    }
    check_gl("screenshot");
    if (!write_png(image, path)) {
        throw std::runtime_error(std::string(path) + ": cannot write the file");
    }
}

static void play(SDL_Window* window) {
    SDL_GL_SetSwapInterval(1);  // The game also works without vsync, so a failure is not an error.
    const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 last = SDL_GetPerformanceCounter();
    double pending = 0.0;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
                return;
            }
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        pending += std::min(static_cast<double>(now - last) / frequency, kMaxFrame);
        last = now;
        for (; pending >= kStep; pending -= kStep) {
            // The logic step of the world goes here (#65).
        }

        int width = 0;
        int height = 0;
        SDL_GL_GetDrawableSize(window, &width, &height);
        draw(width, height);
        SDL_GL_SwapWindow(window);
    }
}

static void run(const char* shot_path) {
    check_sdl(SDL_Init(SDL_INIT_VIDEO) == 0, "cannot start SDL");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    const Uint32 hidden = shot_path != nullptr ? SDL_WINDOW_HIDDEN : 0;
    SDL_Window* window = SDL_CreateWindow("Blightfall", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, 1280, 720,
                                          SDL_WINDOW_OPENGL | hidden);
    check_sdl(window != nullptr, "cannot open a window");
    SDL_GLContext context = SDL_GL_CreateContext(window);
    check_sdl(context != nullptr, "cannot create an OpenGL 3.3 context");
    if (shot_path != nullptr) {
        screenshot(shot_path);
    } else {
        play(window);
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
}

int main(int argc, char** argv) {
    const bool shot = argc == 3 && std::strcmp(argv[1], "--screenshot") == 0;
    if (argc != 1 && !shot) {
        std::fputs("usage: blightfall [--screenshot <file.png>]\n", stderr);
        return 2;
    }
    int exit_code = 0;
    try {
        run(shot ? argv[2] : nullptr);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "blightfall: %s\n", error.what());
        exit_code = 1;
    }
    SDL_Quit();
    return exit_code;
}
