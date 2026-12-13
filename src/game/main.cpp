// The game: blightfall [--screenshot <file>]
#include "core/image.hpp"
#include "game/textures.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

constexpr double kStep = 1.0 / 60.0;  // Seconds in one logic step.
constexpr double kMaxFrame = 0.25;    // A longer frame slows the game down.
constexpr int kShotSize = 720;

using Materials = std::array<Material, kMaterialCount>;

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

static bool quit_requested() {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT ||
            (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
            return true;
        }
    }
    return false;
}

static void clear(int width, int height) {
    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// Shows a bar in the window and the number of ready materials in the title.
static void show_progress(SDL_Window* window, int ready) {
    const std::string title = "Blightfall - loading " + std::to_string(ready) + "/" +
                              std::to_string(kMaterialCount);
    SDL_SetWindowTitle(window, title.c_str());
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(window, &width, &height);
    clear(width, height);
    glEnable(GL_SCISSOR_TEST);
    glScissor(width / 4, height / 2, width / 2 * (ready + 1) / (kMaterialCount + 1), height / 40);
    glClearColor(0.60f, 0.15f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    SDL_GL_SwapWindow(window);
}

// Copies the albedo textures to the top row and the normal maps to the row below.
// The arena replaces this view (#65).
static void draw(const Materials& materials, int width, int height) {
    clear(width, height);
    const int cell = std::min(width / kMaterialCount, height / 2);
    GLuint source = 0;
    glGenFramebuffers(1, &source);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    for (int i = 0; i < 2 * kMaterialCount; ++i) {
        const Material& material = materials[i % kMaterialCount];
        const bool top = i < kMaterialCount;
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               top ? material.albedo : material.normal, 0);
        const int x = i % kMaterialCount * cell;
        const int y = top ? height : height - cell;  // The first image row goes to the top.
        glBlitFramebuffer(0, 0, kTextureSize, kTextureSize, x, y, x + cell, y - cell,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    glDeleteFramebuffers(1, &source);
    check_gl("draw");
}

// Draws into a framebuffer object, so the window manager and the display have no effect.
static void screenshot(const Materials& materials, const char* path) {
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
    draw(materials, kShotSize, kShotSize);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);

    Image image(kShotSize, 3);
    for (int y = 0; y < kShotSize; ++y) {  // OpenGL starts at the bottom row, a PNG at the top.
        glReadPixels(0, kShotSize - 1 - y, kShotSize, 1, GL_RGB, GL_FLOAT, &image.at(0, y, 0));
    }
    check_gl("screenshot");
    if (!write_png(image, path)) {
        throw std::runtime_error(std::string(path) + ": cannot write the file");
    }
}

static void play(SDL_Window* window, const Materials& materials) {
    SDL_GL_SetSwapInterval(1);  // The game also works without vsync, so a failure is not an error.
    const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 last = SDL_GetPerformanceCounter();
    double pending = 0.0;
    while (!quit_requested()) {
        const Uint64 now = SDL_GetPerformanceCounter();
        pending += std::min(static_cast<double>(now - last) / frequency, kMaxFrame);
        last = now;
        for (; pending >= kStep; pending -= kStep) {
            // The logic step of the world goes here (#65).
        }

        int width = 0;
        int height = 0;
        SDL_GL_GetDrawableSize(window, &width, &height);
        draw(materials, width, height);
        SDL_GL_SwapWindow(window);
    }
}

static void run(const char* shot_path) {
    const auto recipes = read_material_recipes();  // A bad recipe fails before the window opens.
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

    Materials materials{};
    bool quit = false;
    for (int id = 0; id < kMaterialCount && !quit; ++id) {
        if (shot_path == nullptr) {
            show_progress(window, id);
        }
        materials[id] = load_material(recipes[id], id);
        check_gl("cannot load the textures");
        quit = shot_path == nullptr && quit_requested();
    }
    SDL_SetWindowTitle(window, "Blightfall");
    if (shot_path != nullptr) {
        screenshot(materials, shot_path);
    } else if (!quit) {
        play(window, materials);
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
