#include "game/hud.hpp"

#include "game/render.hpp"

#include <algorithm>
#include <cstring>

namespace {

struct Color { float r, g, b, a; };

constexpr Color kBone{0.85f, 0.80f, 0.66f, 0.9f};
constexpr Color kBlood{0.70f, 0.07f, 0.05f, 0.9f};
constexpr Color kShade{0.02f, 0.02f, 0.02f, 0.6f};

// Only the letters that the HUD uses. Each glyph has 7 rows of 5 pixels. Bit 4 is the left pixel.
struct Glyph { char letter; unsigned char rows[7]; };
constexpr Glyph kGlyphs[] = {
    {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}},
    {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'G', {14, 17, 16, 23, 17, 17, 14}}, {'H', {17, 17, 17, 31, 17, 17, 17}},
    {'I', {14, 4, 4, 4, 4, 4, 14}},      {'L', {16, 16, 16, 16, 16, 16, 31}},
    {'N', {17, 25, 25, 21, 19, 19, 17}}, {'O', {14, 17, 17, 17, 17, 17, 14}},
    {'P', {30, 17, 17, 30, 16, 16, 16}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'S', {15, 16, 16, 14, 1, 1, 30}},   {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'U', {17, 17, 17, 17, 17, 17, 14}}, {'Y', {17, 17, 10, 4, 4, 4, 4}},
};

const char* const kVertexShader = R"(#version 330 core
uniform vec4 box;  // Left, top, right, bottom in clip coordinates.
void main() {
    gl_Position = vec4((gl_VertexID & 1) == 0 ? box.x : box.z,
                       (gl_VertexID & 2) == 0 ? box.y : box.w, 0.0, 1.0);
}
)";

const char* const kFragmentShader = R"(#version 330 core
uniform vec4 tint;
out vec4 color;
void main() { color = tint; }
)";

}  // namespace

Hud::Hud() : program_(link_program(kVertexShader, kFragmentShader)), vertex_array_(0) {
    glGenVertexArrays(1, &vertex_array_);
}

void Hud::draw(const World& world, int width, int height) const {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program_);
    glBindVertexArray(vertex_array_);
    const GLint box = glGetUniformLocation(program_, "box");
    const GLint tint = glGetUniformLocation(program_, "tint");

    // Pixel coordinates from the top left corner.
    const auto rect = [&](int x, int y, int w, int h, Color color) {
        glUniform4f(box, 2.0f * x / width - 1, 1 - 2.0f * y / height, 2.0f * (x + w) / width - 1,
                    1 - 2.0f * (y + h) / height);
        glUniform4f(tint, color.r, color.g, color.b, color.a);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    };
    const auto text_width = [](const char* text, int pixel) {
        return (static_cast<int>(std::strlen(text)) * 6 - 1) * pixel;
    };
    const auto text = [&](int x, int y, int pixel, const char* letters, Color color) {
        for (; *letters != '\0'; ++letters, x += 6 * pixel) {
            for (const Glyph& glyph : kGlyphs) {
                for (int bit = 0; glyph.letter == *letters && bit < 35; ++bit) {
                    if ((glyph.rows[bit / 5] >> (4 - bit % 5) & 1) != 0) {
                        rect(x + bit % 5 * pixel, y + bit / 5 * pixel, pixel, pixel, color);
                    }
                }
            }
        }
    };

    const int unit = std::max(std::min(width, height) / 240, 1);  // Scales the HUD.
    const Player& player = world.player;
    if (world.state == State::playing && player.hurt > 0) {
        rect(0, 0, width, height, {0.6f, 0.0f, 0.0f, 0.4f * player.hurt / kHurtTime});
    }

    const int margin = 6 * unit;
    const int bar = 80 * unit;
    const int bar_y = height - margin - 8 * unit;
    const float health = std::clamp(player.health / kPlayerHealth, 0.0f, 1.0f);
    rect(margin - unit, bar_y - unit, bar + 2 * unit, 8 * unit, kShade);
    rect(margin, bar_y, static_cast<int>(bar * health), 6 * unit, kBlood);

    // One square for each nest. A destroyed nest is dark.
    text(margin, margin, unit, "NESTS", kBone);
    int x = margin + text_width("NESTS", unit) + 4 * unit;
    for (int i = 0; i < static_cast<int>(world.nests.size()); ++i, x += 9 * unit) {
        rect(x, margin, 7 * unit, 7 * unit, i < world.nests_left() ? kBlood : kShade);
    }

    const auto centered = [&](int y, int pixel, const char* letters, Color color) {
        text((width - text_width(letters, pixel)) / 2, y, pixel, letters, color);
    };
    if (world.state == State::playing) {
        rect(width / 2 - 4 * unit, height / 2, 3 * unit, unit, kBone);
        rect(width / 2 + 2 * unit, height / 2, 3 * unit, unit, kBone);
        rect(width / 2, height / 2 - 4 * unit, unit, 3 * unit, kBone);
        rect(width / 2, height / 2 + 2 * unit, unit, 3 * unit, kBone);
    } else {
        const bool won = world.state == State::won;
        rect(0, 0, width, height, won ? Color{0, 0, 0, 0.6f} : Color{0.12f, 0, 0, 0.75f});
        centered(height / 2 - 20 * unit, (won ? 2 : 4) * unit, won ? "BLIGHT DESTROYED" : "YOU DIED",
                 won ? kBone : kBlood);
        centered(height / 2 + 20 * unit, unit, "PRESS R TO RESTART", kBone);
    }
    glDisable(GL_BLEND);
}
