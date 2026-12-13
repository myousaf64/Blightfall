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
        world.nests = {{{-100, -100}, kNestHealth, 1e9f, 0}};  // Only the walls are in the way.
        Input input{};
        for (int i = 0; i < 600; ++i) {
            if (i % 40 == 0) {
                input.forward = rng.next_float() * 2 - 1;
                input.right = rng.next_float() * 2 - 1;
                input.yaw_delta = rng.next_float() * 0.1f - 0.05f;
            }
            const Vec2 before = world.player.pos;
            world.step(input, dt);
            CHECK(wall_distance(world.player.pos) > kPlayerRadius - 0.002f);
            CHECK(distance(before, world.player.pos) < kPlayerSpeed * dt + 0.002f);
        }
    }
}

static const Input kFire{0, 0, 0, 0, true};

// The player looks north from (12, 12). The target is 2 cells away.
static World range_world(float pitch) {
    World world;
    world.player.pos = centre(12, 12);
    world.player.pitch = pitch;
    world.nests = {{centre(12, 10), kNestHealth, 1e9f, 0}};
    return world;
}

static void test_shot() {
    const auto damage = [](World world) {
        world.step(kFire, kDt);
        return kNestHealth - world.nests[0].health;
    };
    CHECK(damage(range_world(0)) == kFireDamage);
    CHECK(damage(range_world(0.5f)) == 0);   // Above the nest.
    CHECK(damage(range_world(-0.3f)) == kFireDamage);
    CHECK(damage(range_world(-1.0f)) == 0);  // The floor stops the shot.
    World aside = range_world(0);
    aside.player.yaw = 0.3f;
    CHECK(damage(aside) == 0);
    aside.player.yaw = kPi;
    CHECK(damage(aside) == 0);
    World walled = range_world(0);
    walled.nests[0].pos = centre(12, 5);
    CHECK(damage(walled) == 0);

    World shielded = range_world(0);
    shielded.creatures = {{centre(12, 11), 0, kCreatureHealth, 0, 0}};
    shielded.step(kFire, kDt);
    CHECK(shielded.nests[0].health == kNestHealth && shielded.creatures[0].hurt > 0);
    CHECK(shielded.creatures[0].health == kCreatureHealth - kFireDamage);
    shielded.player.cooldown = 0;
    shielded.step(kFire, kDt);
    CHECK(shielded.creatures.empty());

    World held = range_world(0);
    for (int i = 0; i < 122; ++i) {
        held.step(kFire, kDt);
    }
    const float shots = (kNestHealth - held.nests[0].health) / kFireDamage;
    CHECK(shots >= 2 / kFireCooldown - 1 && shots <= 2 / kFireCooldown + 1);
}

static void test_nest_is_solid() {
    World world = range_world(0);
    for (int i = 0; i < 120; ++i) {
        world.step({1, 0, 0, 0, false}, kDt);
        CHECK(distance(world.player.pos, world.nests[0].pos) > kPlayerRadius + kNestRadius - 0.002f);
    }
}

static void test_creatures() {
    World world;
    std::size_t most = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        world.player.health = kPlayerHealth;
        world.step({}, kDt);
        most = std::max(most, world.creatures.size());
        for (const Creature& creature : world.creatures) {
            CHECK(wall_distance(creature.pos) > kCreatureRadius - 0.002f);
        }
    }
    CHECK(most == static_cast<std::size_t>(kMaxCreatures));
    for (std::size_t i = 0; i < most; ++i) {
        CHECK(distance(world.creatures[i].pos, world.player.pos) < 5);
        for (std::size_t j = 0; j < i; ++j) {
            CHECK(distance(world.creatures[i].pos, world.creatures[j].pos) > kCreatureRadius);
        }
    }

    // A creature in the far corner finds the player and obeys the attack cooldown.
    World chase = range_world(0);
    chase.player.pos = centre(1, 22);
    chase.creatures = {{centre(22, 1), 0, kCreatureHealth, 0, 0}};
    int steps = 0;
    for (; chase.player.health == kPlayerHealth; ++steps) {
        CHECK(steps < 60 * 60);
        chase.step({}, kDt);
    }
    CHECK(static_cast<float>(steps) * kDt > 42 * kCell / kCreatureSpeed * 0.7f);
    CHECK(chase.player.health == kPlayerHealth - kAttackDamage && chase.player.hurt > 0);
    for (int i = 0; i < 30; ++i) {
        chase.step({}, kDt);
    }
    CHECK(chase.player.health == kPlayerHealth - kAttackDamage);
}

static bool visible(Vec2 from, Vec2 to) {
    for (int i = 0; i <= 100; ++i) {
        const float t = static_cast<float>(i) / 100;
        if (wall_distance({from.x + (to.x - from.x) * t, from.z + (to.z - from.z) * t}) < 0.1f) {
            return false;
        }
    }
    return true;
}

// Shoots the nearest creature or nest in sight. Else walks to the nearest nest.
// The turn speed has a limit and the aim has an error.
static Input bot(const World& world, Rng& rng) {
    const Vec2 pos = world.player.pos;
    Vec2 goal{};
    float nearest = 12;
    bool shoot = false;
    const auto look = [&](Vec2 target) {
        if (distance(pos, target) < nearest && visible(pos, target)) {
            nearest = distance(pos, target);
            goal = target;
            shoot = true;
        }
    };
    for (const Creature& creature : world.creatures) {
        look(creature.pos);
    }
    int best = 1000;
    for (const Nest& nest : world.nests) {
        if (nest.health <= 0) {
            continue;
        }
        if (!shoot) {
            look(nest.pos);
        }
        const std::vector<int> field = distances(nest.pos);
        const int at = cell(pos.z) * map_width() + cell(pos.x);
        for (int next : {at - 1, at + 1, at - map_width(), at + map_width()}) {
            const int steps = field[static_cast<std::size_t>(next)];
            if (!shoot && steps >= 0 && steps < best) {
                best = steps;
                goal = centre(next % map_width(), next / map_width());
            }
        }
    }
    const float turn = std::remainder(std::atan2(goal.x - pos.x, pos.z - goal.z) - world.player.yaw, 2 * kPi);
    const float noise = rng.next_float() * 0.1f - 0.05f;
    const float pitch = shoot ? std::atan2(1.0f - kEyeHeight, nearest) : 0;
    return {!shoot && std::fabs(turn) < 0.5f ? 1.0f : 0.0f, 0, std::clamp(turn + noise, -0.05f, 0.05f),
            pitch - world.player.pitch, shoot && std::fabs(turn) < 0.1f};
}

static void test_win_and_restart() {
    World world;
    Rng rng(42);
    int steps = 0;
    for (; world.state == State::playing; ++steps) {
        CHECK(steps < 60 * 300);
        world.step(bot(world, rng), kDt);
    }
    std::printf("win: %.0f s, health %.0f\n", steps * kDt, world.player.health);
    CHECK(world.state == State::won && world.nests_left() == 0 && world.player.health > 0);
    const Vec2 end = world.player.pos;
    world.step({1, 1, 1, 0, true}, kDt);
    CHECK(distance(world.player.pos, end) == 0);

    world = World();
    CHECK(world.state == State::playing && world.nests_left() == 5 && world.creatures.empty());
    CHECK(world.player.health == kPlayerHealth && distance(world.player.pos, end) > 1);
}

static void test_loss() {
    World world;
    int steps = 0;
    for (; world.state == State::playing; ++steps) {
        CHECK(steps < 60 * 120);
        world.step({}, kDt);
    }
    std::printf("loss: %.0f s\n", steps * kDt);
    CHECK(world.state == State::lost && world.player.health == 0 && world.nests_left() == 5);
}

int main() {
    test_map();
    test_movement();
    test_slide();
    test_walls_are_solid();
    test_shot();
    test_nest_is_solid();
    test_creatures();
    test_win_and_restart();
    test_loss();
    return 0;
}
