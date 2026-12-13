#include "check.hpp"
#include "core/rng.hpp"
#include "game/world.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

static constexpr float kDt = 1.0f / 60.0f;
static constexpr float kPi = 3.14159265f;

static bool near(float a, float b) { return std::fabs(a - b) < 0.002f; }
static float distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static int cell(float metres) { return static_cast<int>(std::floor(metres / kCell)); }
static Vec2 centre(int col, int row) {
    return {(static_cast<float>(col) + 0.5f) * kCell, (static_cast<float>(row) + 0.5f) * kCell};
}

// Number of cells from each floor cell to the goal, or -1.
static std::vector<int> distances(Vec2 goal) {
    const int width = map_width();
    std::vector<int> field(static_cast<std::size_t>(width * map_height()), -1);
    std::vector<int> queue{cell(goal.z) * width + cell(goal.x)};
    field[static_cast<std::size_t>(queue[0])] = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const int at = queue[i];
        for (int next : {at - 1, at + 1, at - width, at + width}) {
            if (!is_wall(next % width, next / width) && field[static_cast<std::size_t>(next)] < 0) {
                field[static_cast<std::size_t>(next)] = field[static_cast<std::size_t>(at)] + 1;
                queue.push_back(next);
            }
        }
    }
    return field;
}

static void test_map() {
    const World world;
    for (int i = 0; i < map_width(); ++i) {
        CHECK(is_wall(i, 0) && is_wall(i, map_height() - 1));
    }
    for (int i = 0; i < map_height(); ++i) {
        CHECK(is_wall(0, i) && is_wall(map_width() - 1, i));
    }
    CHECK(is_wall(-1, 5) && is_wall(5, -1) && is_wall(map_width(), 5) && is_wall(5, map_height()));
    CHECK(!is_wall(cell(world.player.pos.x), cell(world.player.pos.z)));
    const std::vector<int> field = distances(world.player.pos);
    for (int row = 0; row < map_height(); ++row) {
        for (int col = 0; col < map_width(); ++col) {
            CHECK(is_wall(col, row) == (field[static_cast<std::size_t>(row * map_width() + col)] < 0));
        }
    }
    CHECK(world.nests.size() == 5 && world.nests_left() == 5);
    for (const Nest& nest : world.nests) {
        const int col = cell(nest.pos.x);
        const int row = cell(nest.pos.z);
        CHECK(field[static_cast<std::size_t>(row * map_width() + col)] >= 10);
        for (int i = 0; i < 9; ++i) {
            CHECK(!is_wall(col - 1 + i % 3, row - 1 + i / 3));
        }
    }
}

static void test_movement() {
    const float stride = kPlayerSpeed * kDt;
    const Vec2 start = World().player.pos;
    const auto moved = [&](Input input) {
        World world;
        world.step(input, kDt);
        return Vec2{world.player.pos.x - start.x, world.player.pos.z - start.z};
    };
    const Vec2 ahead = moved({1, 0, 0, 0, false});
    CHECK(near(ahead.x, 0.0f) && near(ahead.z, -stride));
    const Vec2 right = moved({0, 1, 0, 0, false});
    CHECK(near(right.x, stride) && near(right.z, 0.0f));
    const Vec2 turned = moved({1, 0, kPi / 2, 0, false});
    CHECK(near(turned.x, stride) && near(turned.z, 0.0f));
    const Vec2 diagonal = moved({1, 1, 0, 0, false});
    CHECK(near(std::hypot(diagonal.x, diagonal.z), stride) && near(diagonal.x, -diagonal.z));
    CHECK(near(moved({0.5f, 0, 0, 0, false}).z, -stride / 2));

    World world;
    world.step({0, 0, 0, 9, false}, kDt);
    CHECK(world.player.pitch == 1.5f);
    world.step({0, 0, 0, -9, false}, kDt);
    CHECK(world.player.pitch == -1.5f);
}

// The slide crosses the seams between wall cells.
static void test_slide() {
    World world;
    world.player.pos = {2.0f * kCell, 8.0f * kCell - kPlayerRadius};
    const Vec2 start = world.player.pos;
    for (int i = 0; i < 60; ++i) {
        world.step({-1, 1, 0, 0, false}, kDt);
    }
    CHECK(std::fabs(world.player.pos.x - start.x - kPlayerSpeed / std::sqrt(2.0f)) < 0.01f);
    CHECK(near(world.player.pos.z, start.z));
}

static float wall_distance(Vec2 pos) {
    float nearest = 100.0f;
    for (int row = cell(pos.z) - 1; row <= cell(pos.z) + 1; ++row) {
        for (int col = cell(pos.x) - 1; col <= cell(pos.x) + 1; ++col) {
            const float left = static_cast<float>(col) * kCell;
            const float top = static_cast<float>(row) * kCell;
            if (is_wall(col, row)) {
                nearest = std::min(nearest, distance(pos, {std::clamp(pos.x, left, left + kCell),
                                                           std::clamp(pos.z, top, top + kCell)}));
            }
        }
    }
    return nearest;
}

// Random walks from each floor cell, also with a very long time step.
static void test_walls_are_solid() {
    Rng rng(42);
    for (int start = 0; start < map_width() * map_height(); ++start) {
        if (is_wall(start % map_width(), start / map_width())) {
            continue;
        }
        const float dt = start % 4 == 0 ? 1.0f : kDt;
        World world;
        world.player.pos = centre(start % map_width(), start / map_width());
        Input input{};
        for (int i = 0; i < 600; ++i) {
            if (i % 40 == 0) {
                input.forward = rng.next_float() * 2 - 1;
                input.right = rng.next_float() * 2 - 1;
                input.yaw_delta = rng.next_float() * 0.1f - 0.05f;
            }
            const Vec2 before = world.player.pos;
            world.step(input, dt);
            world.player.health = kPlayerHealth;
            CHECK(wall_distance(world.player.pos) > kPlayerRadius - 0.002f);
            CHECK(distance(before, world.player.pos) < kPlayerSpeed * dt + 0.002f);
        }
    }
}

int main() {
    test_map();
    test_movement();
    test_slide();
    test_walls_are_solid();
    return 0;
}
