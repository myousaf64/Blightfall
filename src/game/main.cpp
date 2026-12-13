// The game: blightfall [--screenshot <file> [fight|won|lost]]
#include "core/image.hpp"
#include "game/render.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

constexpr double kStep = 1.0 / 60.0;  // Seconds in one logic step.
constexpr double kMaxFrame = 0.25;    // A longer frame slows the game down.
constexpr int kShotSize = 720;
constexpr float kMouseTurn = 0.0022f;  // Radians for one mouse count.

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

// Adds the mouse events to the input. Returns false if the player quits.
static bool read_events(Input& input) {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT ||
            (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
            return false;
        }
        if (event.type == SDL_MOUSEMOTION) {
            input.yaw_delta += static_cast<float>(event.motion.xrel) * kMouseTurn;
            input.pitch_delta -= static_cast<float>(event.motion.yrel) * kMouseTurn;
        } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            input.fire = true;  // A click between two logic steps also counts.
        }
    }
    return true;
}

// Shows a bar in the window and the number of ready materials in the title.
static void show_progress(SDL_Window* window, int ready) {
    const std::string title = "Blightfall - loading " + std::to_string(ready) + "/" +
                              std::to_string(kMaterialCount);
    SDL_SetWindowTitle(window, title.c_str());
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(window, &width, &height);
    glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(width / 4, height / 2, width / 2 * (ready + 1) / (kMaterialCount + 1), height / 40);
    glClearColor(0.60f, 0.15f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    SDL_GL_SwapWindow(window);
}

// Puts the player in front of a nest and a creature, so that a screenshot shows everything.
// Throws std::runtime_error for an unknown scene.
static World make_scene(const std::string& scene) {
    World world;
    const Vec2 pos = world.player.pos;
    if (scene == "fight") {
        world.player.health = 60;
        world.player.cooldown = kFireCooldown;
        world.player.hurt = kHurtTime / 3;
        world.nests.push_back({{pos.x - 1.8f, pos.z - 5}, kNestHealth, 1, 0});
        world.nests.push_back({{pos.x - 3.5f, pos.z - 4}, 0, 1, 0});
        world.creatures.push_back({{pos.x + 0.2f, pos.z - 4}, 3.1f, kCreatureHealth, 1, 0});
        world.creatures.push_back({{pos.x + 1.5f, pos.z - 3}, 3.6f, kCreatureHealth, 1, kHurtTime});
    } else if (scene == "won") {
        world.state = State::won;
        for (Nest& nest : world.nests) {
            nest.health = 0;
        }
        // The last hit stays in the world, but the end screens must not show it.
        world.nests.push_back({{pos.x - 1.8f, pos.z - 5}, 0, 1, kHurtTime});
        world.player.hurt = kHurtTime;
    } else if (scene == "lost") {
        world.state = State::lost;
        world.player.health = 0;
        world.player.hurt = kHurtTime;
    } else if (!scene.empty()) {
        throw std::runtime_error("unknown scene '" + scene + "'");
    }
    return world;
}

// Draws into a framebuffer object, so the window manager and the display have no effect.
static void screenshot(const Renderer& renderer, const World& world, const char* path) {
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
    renderer.draw(world, 0, kShotSize, kShotSize);

    Image image(kShotSize, 3);
    for (int y = 0; y < kShotSize; ++y) {  // OpenGL starts at the bottom row, a PNG at the top.
        glReadPixels(0, kShotSize - 1 - y, kShotSize, 1, GL_RGB, GL_FLOAT, &image.at(0, y, 0));
    }
    check_gl("screenshot");
    if (!write_png(image, path)) {
        throw std::runtime_error(std::string(path) + ": cannot write the file");
    }
}

static void play(SDL_Window* window, const Renderer& renderer) {
    SDL_GL_SetSwapInterval(1);  // The game also works without vsync, so a failure is not an error.
    check_sdl(SDL_SetRelativeMouseMode(SDL_TRUE) == 0, "cannot capture the mouse");
    SDL_FlushEvent(SDL_MOUSEMOTION);
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    World world;
    Input input{};
    const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 last = SDL_GetPerformanceCounter();
    double pending = 0.0;
    while (read_events(input)) {
        input.forward = static_cast<float>(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]);
        input.right = static_cast<float>(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]);
        const Uint64 now = SDL_GetPerformanceCounter();
        if (world.state != State::playing && keys[SDL_SCANCODE_R] != 0) {
            world = World();
        }
        pending += std::min(static_cast<double>(now - last) / frequency, kMaxFrame);
        last = now;
        for (; pending >= kStep; pending -= kStep) {
            input.fire |= (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
            world.step(input, static_cast<float>(kStep));
            input.yaw_delta = 0;  // The first step uses the mouse. With no step, it waits.
            input.pitch_delta = 0;
            input.fire = false;
        }

        int width = 0;
        int height = 0;
        SDL_GL_GetDrawableSize(window, &width, &height);
        renderer.draw(world, static_cast<float>(SDL_GetTicks()) / 1000, width, height);
        check_gl("draw");
        SDL_GL_SwapWindow(window);
    }
}

static void run(const char* shot_path, const std::string& scene) {
    const World shot_world = make_scene(scene);
    const auto recipes = read_material_recipes();  // A bad recipe fails before the window opens.
    check_sdl(SDL_Init(SDL_INIT_VIDEO) == 0, "cannot start SDL");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    const Uint32 hidden = shot_path != nullptr ? SDL_WINDOW_HIDDEN : 0;
    SDL_Window* window = SDL_CreateWindow("Blightfall", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, 1280, 720,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | hidden);
    check_sdl(window != nullptr, "cannot open a window");
    SDL_GLContext context = SDL_GL_CreateContext(window);
    check_sdl(context != nullptr, "cannot create an OpenGL 3.3 context");

    Materials materials{};
    Input ignored{};
    bool quit = false;
    for (int id = 0; id < kMaterialCount && !quit; ++id) {
        if (shot_path == nullptr) {
            show_progress(window, id);
        }
        materials[id] = load_material(recipes[id], id);
        check_gl("cannot load the textures");
        quit = shot_path == nullptr && !read_events(ignored);
    }
    SDL_SetWindowTitle(window, "Blightfall");
    const Renderer renderer(materials);
    check_gl("cannot build the arena");
    if (shot_path != nullptr) {
        screenshot(renderer, shot_world, shot_path);
    } else if (!quit) {
        play(window, renderer);
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
}

int main(int argc, char** argv) {
    const bool shot = (argc == 3 || argc == 4) && std::strcmp(argv[1], "--screenshot") == 0;
    if (argc != 1 && !shot) {
        std::fputs("usage: blightfall [--screenshot <file.png> [fight|won|lost]]\n", stderr);
        return 2;
    }
    int exit_code = 0;
    try {
        run(shot ? argv[2] : nullptr, argc == 4 ? argv[3] : "");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "blightfall: %s\n", error.what());
        exit_code = 1;
    }
    SDL_Quit();
    return exit_code;
}
