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
uniform vec3 eye;
uniform mat3 camera;  // Columns: right, up, forward.
uniform vec2 focal;
uniform vec2 depth;
out vec3 position;
out vec3 normal;
out vec3 tangent;
out vec2 uv;
void main() {
    position = in_position;
    normal = in_normal;
    tangent = in_tangent;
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
    float power = 8.0 * cone / (1.0 + 0.25 * range + 0.05 * range * range);
    float diffuse = max(dot(n, l), 0.0);
    float shine = 0.25 * pow(max(dot(n, normalize(l + to_eye)), 0.0), 32.0);
    vec3 lamp = vec3(1.0, 0.82, 0.58) * power;
    vec3 light = albedo * (vec3(0.020, 0.024, 0.034) + lamp * diffuse) + lamp * shine * albedo.g;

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

GLuint link(const char* vertex_source, const char* fragment_source) {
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
    : materials_(materials), program_(link(kVertexShader, kFragmentShader)) {
    const auto meshes = build_arena();
    for (int id = 0; id < kMaterialCount; ++id) {
        arena_[id] = {upload(meshes[id]), static_cast<GLsizei>(meshes[id].size())};
    }
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "albedo_map"), 0);
    glUniform1i(glGetUniformLocation(program_, "normal_map"), 1);
}

void Renderer::draw(const World& world, int width, int height) const {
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
    for (int id = 0; id < kMaterialCount; ++id) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, materials_[id].albedo);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, materials_[id].normal);
        glBindVertexArray(arena_[id].vertex_array);
        glDrawArrays(GL_TRIANGLES, 0, arena_[id].vertices);
    }
}
