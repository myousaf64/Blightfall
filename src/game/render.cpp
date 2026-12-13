#include "game/render.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace {

constexpr float kNear = 0.05f;
constexpr float kFar = 100.0f;
constexpr float kFocal = 1.43f;  // 1 / tan(half of the vertical view angle of 70 degrees).

struct Vec3 { float x, y, z; };

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 normalize(Vec3 a) { return a * (1 / std::sqrt(dot(a, a))); }
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec3 tangent;  // The direction of +u. The texture goes up along cross(normal, tangent).
    float u, v;
};

const char* const kVertexShader = R"(#version 330 core
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_tangent;
layout(location = 3) in vec2 in_uv;
uniform mat3 model;
uniform vec3 offset;
uniform vec3 eye;
uniform mat3 camera;  // Columns: right, up, forward.
uniform vec2 focal;
uniform vec2 depth;
out vec3 position;
out vec3 normal;
out vec3 tangent;
out vec2 uv;
void main() {
    position = model * in_position + offset;
    normal = normalize(transpose(inverse(model)) * in_normal);
    tangent = normalize(model * in_tangent);
    uv = in_uv;
    vec3 view = (position - eye) * camera;
    gl_Position = vec4(view.xy * focal, view.z * depth.x + depth.y, view.z);
}
)";

const char* const kFragmentShader = R"(#version 330 core
in vec3 position;
in vec3 normal;
in vec3 tangent;
in vec2 uv;
uniform vec3 eye;
uniform mat3 camera;
uniform vec4 glow;     // A color and its part of the result.
uniform float muzzle;  // Light of the shot.
uniform sampler2D albedo_map;
uniform sampler2D normal_map;
out vec4 color;
void main() {
    vec3 albedo = texture(albedo_map, uv).rgb;
    vec3 bump = texture(normal_map, uv).rgb * 2.0 - 1.0;
    vec3 n = normalize(mat3(tangent, cross(normal, tangent), normal) * bump);

    // The lamp stays inside the player radius, so it is never in a wall.
    // It has a bright cone and a weak halo.
    vec3 to_lamp = eye + camera * vec3(0.15, -0.15, 0.0) - position;
    float range = length(to_lamp);
    vec3 l = to_lamp / range;
    vec3 to_eye = normalize(eye - position);
    float cone = 0.12 + 0.88 * smoothstep(0.70, 0.96, dot(-l, camera[2]));
    float power = 8.0 * (cone + muzzle) / (1.0 + 0.25 * range + 0.05 * range * range);
    float diffuse = max(dot(n, l), 0.0);
    float shine = 0.25 * pow(max(dot(n, normalize(l + to_eye)), 0.0), 32.0);
    vec3 lamp = vec3(1.0, 0.82, 0.58) * power;
    vec3 light = albedo * (vec3(0.020, 0.024, 0.034) + lamp * diffuse) + lamp * shine * albedo.g;

    light = mix(light, glow.rgb, glow.a);
    float away = length(eye - position);
    light = mix(vec3(0.006, 0.009, 0.010), light, exp(-0.004 * away * away));
    color = vec4(pow(light / (1.0 + light), vec3(1.0 / 2.2)), 1.0);
}
)";

GLuint compile(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok == 0) {
        char log[1024] = "";
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("cannot compile a shader: ") + log);
    }
    return shader;
}

}  // namespace

GLuint link_program(const char* vertex_source, const char* fragment_source) {
    const GLuint program = glCreateProgram();
    glAttachShader(program, compile(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(program, compile(GL_FRAGMENT_SHADER, fragment_source));
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok == 0) {
        char log[1024] = "";
        glGetProgramInfoLog(program, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("cannot link a shader: ") + log);
    }
    return program;
}

namespace {

// Adds a rectangle. The corner is at the bottom left when you look at the front side.
// One texture repeat is one cell wide, and it continues across the cells.
void add_quad(std::vector<Vertex>& mesh, Vec3 corner, Vec3 normal, Vec3 tangent, float width,
              float height) {
    const Vec3 up = cross(normal, tangent);
    const float corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
    for (const auto& [s, t] : corners) {
        const Vec3 p = corner + tangent * (s * width) + up * (t * height);
        mesh.push_back({p, normal, tangent, dot(p, tangent) / kCell, -dot(p, up) / kCell});
    }
}

std::array<std::vector<Vertex>, kMaterialCount> build_arena() {
    std::array<std::vector<Vertex>, kMaterialCount> meshes;
    for (int row = 0; row < map_height(); ++row) {
        for (int col = 0; col < map_width(); ++col) {
            if (is_wall(col, row)) {
                continue;
            }
            const float x = col * kCell;
            const float z = row * kCell;
            add_quad(meshes[kStone], {x, 0, z + kCell}, {0, 1, 0}, {1, 0, 0}, kCell, kCell);
            add_quad(meshes[kRustMetal], {x, kWallHeight, z}, {0, -1, 0}, {1, 0, 0}, kCell, kCell);
            const int sides[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (const auto& [dx, dz] : sides) {
                if (is_wall(col + dx, row + dz)) {
                    const float half = kCell / 2;
                    const Vec3 normal{static_cast<float>(-dx), 0, static_cast<float>(-dz)};
                    const Vec3 tangent = cross({0, 1, 0}, normal);
                    const Vec3 corner = Vec3{x + half, 0, z + half} + (normal + tangent) * -half;
                    add_quad(meshes[kBrickWall], corner, normal, tangent, kCell, kWallHeight);
                }
            }
        }
    }
    return meshes;
}

// Adds a closed ellipsoid with lumps. It tiles the texture around the y axis.
void add_blob(std::vector<Vertex>& mesh, Vec3 center, Vec3 radius, float lumps) {
    constexpr int kSides = 24;
    constexpr int kRings = 14;
    constexpr float kPi = 3.14159265f;
    const auto point = [&](float u, float v) {
        const float a = u * 2 * kPi;
        const float b = v * kPi;
        const float bump = 1 + lumps * std::sin(b) * std::sin(5 * a + 3 * b) * std::sin(7 * b + 1);
        return Vec3{radius.x * std::sin(b) * std::cos(a), radius.y * std::cos(b),
                    -radius.z * std::sin(b) * std::sin(a)} * bump;
    };
    const auto vertex = [&](int side, int ring) {
        const float u = static_cast<float>(side) / kSides;
        const float v = std::clamp(static_cast<float>(ring) / kRings, 0.01f, 0.99f);
        const Vec3 tangent = normalize(point(u + 0.01f, v) + point(u - 0.01f, v) * -1);
        const Vec3 down = point(u, v + 0.005f) + point(u, v - 0.005f) * -1;
        return Vertex{center + point(u, v), normalize(cross(down, tangent)), tangent, u * 2, v};
    };
    for (int ring = 0; ring < kRings; ++ring) {
        for (int side = 0; side < kSides; ++side) {
            const int corners[6][2] = {{0, 0}, {0, 1}, {1, 1}, {0, 0}, {1, 1}, {1, 0}};
            for (const auto& [s, r] : corners) {
                mesh.push_back(vertex(side + s, ring + r));
            }
        }
    }
}

void add_box(std::vector<Vertex>& mesh, Vec3 center, Vec3 size) {
    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const float sizes[3] = {size.x, size.y, size.z};
    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        const int k = (i + 2) % 3;
        for (const float side : {-1.0f, 1.0f}) {  // up = cross(normal, tangent) is side * axis k.
            const Vec3 normal = axes[i] * side;
            const Vec3 corner = center + (normal * sizes[i] + axes[j] * -sizes[j] +
                                          axes[k] * (-side * sizes[k])) * 0.5f;
            add_quad(mesh, corner, normal, axes[j], sizes[j], sizes[k]);
        }
    }
}

// A nest stays 0.76 m or less from its axis, so a shot at its visible foot hits.
// The bodies stand at y = 0 and look along -z.
std::vector<Vertex> build_nest() {
    std::vector<Vertex> mesh;
    add_blob(mesh, {0, 0.75f, 0}, {0.62f, 1.15f, 0.62f}, 0.22f);
    add_blob(mesh, {0.28f, 0.3f, 0.22f}, {0.34f, 0.50f, 0.34f}, 0.15f);
    add_blob(mesh, {-0.34f, 0.25f, 0.14f}, {0.33f, 0.45f, 0.33f}, 0.15f);
    add_blob(mesh, {0.03f, 0.25f, -0.37f}, {0.33f, 0.40f, 0.33f}, 0.15f);
    return mesh;
}

std::vector<Vertex> build_creature() {
    std::vector<Vertex> mesh;
    add_blob(mesh, {0, 0.95f, 0.05f}, {0.30f, 0.45f, 0.26f}, 0.20f);
    add_blob(mesh, {0, 1.45f, -0.12f}, {0.19f, 0.23f, 0.22f}, 0.12f);
    for (const float side : {-1.0f, 1.0f}) {
        add_blob(mesh, {side * 0.15f, 0.35f, 0.05f}, {0.10f, 0.42f, 0.11f}, 0.15f);
        add_blob(mesh, {side * 0.32f, 1.05f, -0.12f}, {0.08f, 0.09f, 0.27f}, 0.15f);
    }
    return mesh;
}

std::vector<Vertex> build_eyes() {
    std::vector<Vertex> mesh;
    add_blob(mesh, {-0.08f, 1.50f, -0.31f}, {0.035f, 0.025f, 0.03f}, 0);
    add_blob(mesh, {0.08f, 1.50f, -0.31f}, {0.035f, 0.025f, 0.03f}, 0);
    return mesh;
}

// In the space of the camera: x is right, y is up, and the view is along -z.
std::vector<Vertex> build_gun() {
    std::vector<Vertex> mesh;
    add_box(mesh, {0, 0, -0.45f}, {0.045f, 0.05f, 0.50f});
    add_box(mesh, {0, -0.02f, -0.22f}, {0.08f, 0.11f, 0.30f});
    add_box(mesh, {0, -0.12f, -0.14f}, {0.05f, 0.16f, 0.07f});
    return mesh;
}

GLuint upload(const std::vector<Vertex>& vertices) {
    GLuint vertex_array = 0;
    GLuint buffer = 0;
    glGenVertexArrays(1, &vertex_array);
    glBindVertexArray(vertex_array);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    const std::size_t offsets[4] = {offsetof(Vertex, position), offsetof(Vertex, normal),
                                    offsetof(Vertex, tangent), offsetof(Vertex, u)};
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, i < 3 ? 3 : 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void*>(offsets[i]));
    }
    return vertex_array;
}

}  // namespace

Renderer::Renderer(const Materials& materials)
    : materials_(materials), program_(link_program(kVertexShader, kFragmentShader)) {
    const auto mesh = [](const std::vector<Vertex>& vertices) {
        return Mesh{upload(vertices), static_cast<GLsizei>(vertices.size())};
    };
    const auto arena = build_arena();
    for (int id = 0; id < kMaterialCount; ++id) {
        arena_[id] = mesh(arena[id]);
    }
    nest_ = mesh(build_nest());
    creature_ = mesh(build_creature());
    eyes_ = mesh(build_eyes());
    gun_ = mesh(build_gun());
    std::vector<Vertex> box;
    add_box(box, {0, 0, 0}, {1, 1, 1});
    box_ = mesh(box);
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "albedo_map"), 0);
    glUniform1i(glGetUniformLocation(program_, "normal_map"), 1);
}

void Renderer::draw(const World& world, float time, int width, int height) const {
    glViewport(0, 0, width, height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    const Player& player = world.player;
    const Vec3 forward{std::sin(player.yaw) * std::cos(player.pitch), std::sin(player.pitch),
                       -std::cos(player.yaw) * std::cos(player.pitch)};
    const Vec3 right{std::cos(player.yaw), 0, std::sin(player.yaw)};
    const Vec3 camera[3] = {right, cross(right, forward), forward};

    glUseProgram(program_);
    const auto uniform = [this](const char* name) { return glGetUniformLocation(program_, name); };
    glUniform3f(uniform("eye"), player.pos.x, kEyeHeight, player.pos.z);
    glUniformMatrix3fv(uniform("camera"), 1, GL_FALSE, &camera[0].x);
    glUniform2f(uniform("focal"), kFocal * height / std::max(width, 1), kFocal);
    glUniform2f(uniform("depth"), (kFar + kNear) / (kFar - kNear),
                -2 * kFar * kNear / (kFar - kNear));
    const float shot_age = player.cooldown > 0 ? kFireCooldown - player.cooldown : kFireCooldown;
    const bool flash = shot_age < 0.06f && world.state == State::playing;
    glUniform1f(uniform("muzzle"), flash ? 0.5f : 0.0f);

    struct Glow { float r, g, b, part; };
    using Basis = std::array<Vec3, 3>;  // The columns are the x, y and z axes.
    const auto draw_mesh = [&](const Mesh& mesh, MaterialId id, Vec3 offset, const Basis& model,
                               Glow glow) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, materials_[id].albedo);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, materials_[id].normal);
        glUniform3f(uniform("offset"), offset.x, offset.y, offset.z);
        glUniformMatrix3fv(uniform("model"), 1, GL_FALSE, &model[0].x);
        glUniform4f(uniform("glow"), glow.r, glow.g, glow.b, glow.part);
        glBindVertexArray(mesh.vertex_array);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertices);
    };
    const Basis identity{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    const Glow none{0, 0, 0, 0};
    const Glow hit{1.0f, 0.35f, 0.15f, 0.5f};
    for (const MaterialId id : {kBrickWall, kStone, kRustMetal}) {
        draw_mesh(arena_[id], id, {0, 0, 0}, identity, none);
    }

    for (const Nest& nest : world.nests) {
        const bool alive = nest.health > 0;  // A destroyed nest is a flat, dark rest.
        const float pulse = std::sin(time * 2.5f + nest.pos.x);
        const float wide = alive ? 1 + 0.05f * pulse : 1.1f;
        const Basis model{{{wide, 0, 0}, {0, alive ? 1 - 0.04f * pulse : 0.12f, 0}, {0, 0, wide}}};
        const Glow rest = alive ? Glow{0.5f, 0.04f, 0.02f, 0.10f + 0.05f * pulse}
                                : Glow{0.01f, 0.01f, 0.01f, 0.8f};
        draw_mesh(nest_, kBlightedFlesh, {nest.pos.x, 0, nest.pos.z}, model,
                  alive && nest.hurt > 0 ? hit : rest);
    }
    for (const Creature& creature : world.creatures) {
        const float bob = std::sin(creature.pos.x * 3.1f + creature.pos.z * 4.3f + time * 2);
        const float s = std::sin(creature.yaw);
        const float c = std::cos(creature.yaw);
        const Basis model{{{c, 0, s}, {0.08f * bob * c, 1, 0.08f * bob * s}, {-s, 0, c}}};
        const Vec3 offset{creature.pos.x, 0.05f * std::fabs(bob), creature.pos.z};
        draw_mesh(creature_, kBlightedFlesh, offset, model, creature.hurt > 0 ? hit : none);
        draw_mesh(eyes_, kBlightedFlesh, offset, model, {2.5f, 1.8f, 0.2f, 1});
    }

    if (world.state != State::lost) {
        const Vec3 up = camera[1];
        const Vec3 eye{player.pos.x, kEyeHeight, player.pos.z};
        const float recoil = 0.07f * std::max(1 - shot_age / kFireCooldown, 0.0f);
        const Vec3 hand = eye + right * 0.20f + up * -0.25f + forward * (0.12f - recoil);
        const Vec3 tip = hand + forward * 0.72f;
        const Glow fire{6.0f, 3.5f, 1.0f, 1};
        if (flash) {  // The walls hide the rest of the beam.
            const Vec3 beam = eye + forward * 50 + tip * -1;
            draw_mesh(box_, kRustMetal, tip + beam * 0.5f,
                      {{right * 0.012f, up * 0.012f, beam * -1}}, fire);
        }
        glClear(GL_DEPTH_BUFFER_BIT);  // The gun does not go into a wall.
        draw_mesh(gun_, kRustMetal, hand, {{right, up, forward * -1}}, none);
        if (flash) {
            const Vec3 a = (right + up) * 0.05f;
            const Vec3 b = (right + up * -1) * 0.05f;
            draw_mesh(box_, kRustMetal, tip, {{a, b, forward * -0.10f}}, fire);
            draw_mesh(box_, kRustMetal, tip, {{right * 0.10f, up * 0.03f, forward * -0.06f}}, fire);
        }
    }
    hud_.draw(world, width, height);
}
