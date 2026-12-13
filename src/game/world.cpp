#include "game/world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

// '#' wall, '.' floor, 'S' start, 'N' nest. Keep the 8 cells around a nest free.
static constexpr int kMapSize = 24;
static constexpr char kMap[kMapSize][kMapSize + 1] = {
    "########################",
    "#......#........#......#",
    "#......#.#....#.#......#",
    "#..N.......N........N..#",
    "#......#.#....#.#......#",
    "#......#........#......#",
    "###.#####.####.#####.###",
    "#......................#",
    "#.####.####..####.####.#",
    "#.#....#........#....#.#",
    "#.#....#........#....#.#",
    "#......#..#..#..#......#",
    "#.#.N................#.#",
    "#.#....#..#..#..#..N.#.#",
    "#.#....#........#....#.#",
    "#.####.####..####.####.#",
    "#......................#",
    "###.#####......#####.###",
    "#......#........#......#",
    "#........#....#........#",
    "#......#........#......#",
    "#......#....S...#......#",
    "#......#........#......#",
    "########################",
};

int map_width() { return kMapSize; }
int map_height() { return kMapSize; }

bool is_wall(int col, int row) {
    return col < 0 || row < 0 || col >= kMapSize || row >= kMapSize || kMap[row][col] == '#';
}

static int cell_of(float metres) { return static_cast<int>(std::floor(metres / kCell)); }

static float length(Vec2 v) { return std::sqrt(v.x * v.x + v.z * v.z); }

// Pushes a circle out of the walls. The deepest overlap goes first, so that the
// seam between two wall cells does not stop a slide.
static Vec2 push_out_of_walls(Vec2 pos, float radius) {
    for (int pass = 0; pass < 4; ++pass) {
        float nearest = radius;
        Vec2 away{0.0f, 0.0f};
        const int col = cell_of(pos.x);
        const int row = cell_of(pos.z);
        for (int r = row - 1; r <= row + 1; ++r) {
            for (int c = col - 1; c <= col + 1; ++c) {
                if (!is_wall(c, r)) {
                    continue;
                }
                const float left = static_cast<float>(c) * kCell;
                const float top = static_cast<float>(r) * kCell;
                const Vec2 offset{pos.x - std::clamp(pos.x, left, left + kCell),
                                  pos.z - std::clamp(pos.z, top, top + kCell)};
                const float distance = length(offset);
                if (distance > 0.0f && distance < nearest) {
                    nearest = distance;
                    away = {offset.x / distance, offset.z / distance};
                }
            }
        }
        if (nearest >= radius) {
            break;
        }
        pos.x += away.x * (radius - nearest);
        pos.z += away.z * (radius - nearest);
    }
    return pos;
}

// Moves in steps shorter than the radius, so the centre never enters a wall.
static Vec2 move_circle(Vec2 pos, Vec2 delta, float radius) {
    const int steps = 1 + static_cast<int>(length(delta) / (radius * 0.5f));
    for (int i = 0; i < steps; ++i) {
        pos.x += delta.x / static_cast<float>(steps);
        pos.z += delta.z / static_cast<float>(steps);
        pos = push_out_of_walls(pos, radius);
    }
    return pos;
}

World::World() : state(State::playing), player{{0.0f, 0.0f}, 0.0f, 0.0f, kPlayerHealth, 0.0f, 0.0f} {
    for (int row = 0; row < kMapSize; ++row) {
        for (int col = 0; col < kMapSize; ++col) {
            const Vec2 centre{(static_cast<float>(col) + 0.5f) * kCell,
                              (static_cast<float>(row) + 0.5f) * kCell};
            if (kMap[row][col] == 'S') {
                player.pos = centre;
            } else if (kMap[row][col] == 'N') {
                const float first = static_cast<float>(nests.size() + 1) * kFirstSpawn;
                nests.push_back({centre, kNestHealth, first, 0.0f});
            }
        }
    }
}

int World::nests_left() const {
    return static_cast<int>(std::count_if(nests.begin(), nests.end(),
                                          [](const Nest& nest) { return nest.health > 0.0f; }));
}

static void move_player(Player& player, const Input& input, float dt) {
    player.yaw += input.yaw_delta;
    player.pitch = std::clamp(player.pitch + input.pitch_delta, -kPitchLimit, kPitchLimit);
    // A diagonal is not faster than a straight line.
    const float size = std::max(1.0f, length({input.forward, input.right}));
    const float distance = kPlayerSpeed * dt / size;
    const float sin_yaw = std::sin(player.yaw);
    const float cos_yaw = std::cos(player.yaw);
    const Vec2 delta{(sin_yaw * input.forward + cos_yaw * input.right) * distance,
                     (sin_yaw * input.right - cos_yaw * input.forward) * distance};
    player.pos = move_circle(player.pos, delta, kPlayerRadius);
}

// Returns the offset that moves a circle at `pos` out of a circle at `other`.
static Vec2 push_apart(Vec2 pos, Vec2 other, float reach) {
    const Vec2 offset{pos.x - other.x, pos.z - other.z};
    const float distance = length(offset);
    if (distance >= reach) {
        return {0.0f, 0.0f};
    }
    if (distance <= 0.0f) {
        return {reach, 0.0f};
    }
    const float scale = (reach - distance) / distance;
    return {offset.x * scale, offset.z * scale};
}

// Distance on the floor from `from` along the unit vector `dir` to the first wall.
static float wall_range(Vec2 from, Vec2 dir) {
    constexpr float kInfinity = std::numeric_limits<float>::infinity();
    int col = cell_of(from.x);
    int row = cell_of(from.z);
    const auto first = [](float pos, int cell, float d) {
        const float edge = static_cast<float>(d > 0.0f ? cell + 1 : cell) * kCell;
        return d == 0.0f ? kInfinity : (edge - pos) / d;
    };
    const float step_x = dir.x == 0.0f ? kInfinity : kCell / std::fabs(dir.x);
    const float step_z = dir.z == 0.0f ? kInfinity : kCell / std::fabs(dir.z);
    float next_x = first(from.x, col, dir.x);
    float next_z = first(from.z, row, dir.z);
    float range = 0.0f;
    while (!is_wall(col, row)) {
        if (next_x < next_z) {
            range = next_x;
            next_x += step_x;
            col += dir.x > 0.0f ? 1 : -1;
        } else {
            range = next_z;
            next_z += step_z;
            row += dir.z > 0.0f ? 1 : -1;
        }
    }
    return range;
}

// Distance on the floor to an upright cylinder, or infinity for a miss.
// `slope` is the height that the ray gains for each metre on the floor.
static float target_range(Vec2 from, Vec2 dir, float slope, Vec2 target, float radius, float height) {
    constexpr float kMiss = std::numeric_limits<float>::infinity();
    const Vec2 offset{target.x - from.x, target.z - from.z};
    const float along = offset.x * dir.x + offset.z * dir.z;
    const float side = offset.x * dir.z - offset.z * dir.x;
    if (std::fabs(side) > radius) {
        return kMiss;
    }
    const float half = std::sqrt(radius * radius - side * side);
    if (along + half < 0.0f) {
        return kMiss;
    }
    const float enter = std::max(0.0f, along - half);
    if (kEyeHeight + slope * enter <= height) {
        return enter;
    }
    // The ray enters above the target. It can still come down on the top.
    const float top = slope < 0.0f ? (height - kEyeHeight) / slope : kMiss;
    return top <= along + half ? top : kMiss;
}

void World::fire() {
    const Vec2 dir{std::sin(player.yaw), -std::cos(player.yaw)};
    const float slope = std::sin(player.pitch) / std::cos(player.pitch);
    float nearest = wall_range(player.pos, dir);
    if (slope < 0.0f) {
        nearest = std::min(nearest, -kEyeHeight / slope);
    } else if (slope > 0.0f) {
        nearest = std::min(nearest, (kWallHeight - kEyeHeight) / slope);
    }
    float* health = nullptr;
    float* hurt = nullptr;
    const auto aim = [&](auto& target, float radius, float height) {
        const float range = target_range(player.pos, dir, slope, target.pos, radius, height);
        if (target.health > 0.0f && range < nearest) {
            nearest = range;
            health = &target.health;
            hurt = &target.hurt;
        }
    };
    for (Nest& nest : nests) {
        aim(nest, kNestRadius, kNestHeight);
    }
    for (Creature& creature : creatures) {
        aim(creature, kCreatureRadius, kCreatureHeight);
    }
    if (health != nullptr) {
        *health -= kFireDamage;
        *hurt = kHurtTime;
    }
    creatures.erase(std::remove_if(creatures.begin(), creatures.end(),
                                   [](const Creature& creature) { return creature.health <= 0.0f; }),
                    creatures.end());
}

void World::spawn(float dt) {
    for (Nest& nest : nests) {
        nest.hurt = std::max(0.0f, nest.hurt - dt);
        nest.spawn_timer -= dt;
        if (nest.health <= 0.0f || nest.spawn_timer > 0.0f) {
            continue;
        }
        nest.spawn_timer = kSpawnInterval;
        if (creatures.size() < static_cast<std::size_t>(kMaxCreatures)) {
            creatures.push_back({nest.pos, 0.0f, kCreatureHealth, 0.0f, 0.0f});
        }
    }
}

// Breadth-first search: the number of cells from each floor cell to the goal, or -1.
static std::vector<int> path_field(Vec2 goal) {
    std::vector<int> field(kMapSize * kMapSize, -1);
    std::vector<int> queue{cell_of(goal.z) * kMapSize + cell_of(goal.x)};
    field[queue[0]] = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const int at = queue[i];
        for (int next : {at - 1, at + 1, at - kMapSize, at + kMapSize}) {
            if (!is_wall(next % kMapSize, next / kMapSize) && field[next] < 0) {
                field[next] = field[at] + 1;
                queue.push_back(next);
            }
        }
    }
    return field;
}

void World::move_creatures(float dt) {
    const std::vector<int> field = path_field(player.pos);
    for (Creature& creature : creatures) {
        creature.hurt = std::max(0.0f, creature.hurt - dt);
        creature.attack_timer = std::max(0.0f, creature.attack_timer - dt);
        // From the next cell the straight line to the player is free.
        Vec2 goal = player.pos;
        const int at = cell_of(creature.pos.z) * kMapSize + cell_of(creature.pos.x);
        if (field[at] > 1) {
            for (int next : {at - 1, at + 1, at - kMapSize, at + kMapSize}) {
                if (field[next] == field[at] - 1) {
                    goal = {(static_cast<float>(next % kMapSize) + 0.5f) * kCell,
                            (static_cast<float>(next / kMapSize) + 0.5f) * kCell};
                }
            }
        }
        const Vec2 way{goal.x - creature.pos.x, goal.z - creature.pos.z};
        const float distance = length(way);
        if (distance > 0.0f) {
            const float stride = std::min(kCreatureSpeed * dt, distance) / distance;
            creature.yaw = std::atan2(way.x, -way.z);
            creature.pos = move_circle(creature.pos, {way.x * stride, way.z * stride}, kCreatureRadius);
        }
    }
    for (std::size_t i = 0; i < creatures.size(); ++i) {
        Creature& creature = creatures[i];
        for (std::size_t j = 0; j < i; ++j) {
            const Vec2 push = push_apart(creature.pos, creatures[j].pos, 2.0f * kCreatureRadius);
            creature.pos = move_circle(creature.pos, {push.x * 0.5f, push.z * 0.5f}, kCreatureRadius);
            creatures[j].pos = move_circle(creatures[j].pos, {push.x * -0.5f, push.z * -0.5f}, kCreatureRadius);
        }
    }
    for (Creature& creature : creatures) {
        const Vec2 push = push_apart(creature.pos, player.pos, kPlayerRadius + kCreatureRadius);
        creature.pos = move_circle(creature.pos, push, kCreatureRadius);
        const Vec2 offset{player.pos.x - creature.pos.x, player.pos.z - creature.pos.z};
        if (length(offset) < kAttackRange && creature.attack_timer <= 0.0f) {
            creature.attack_timer = kAttackCooldown;
            player.health = std::max(0.0f, player.health - kAttackDamage);
            player.hurt = kHurtTime;
        }
    }
}

void World::step(const Input& input, float dt) {
    if (state != State::playing) {
        return;
    }
    player.hurt = std::max(0.0f, player.hurt - dt);
    player.cooldown = std::max(0.0f, player.cooldown - dt);
    move_player(player, input, dt);
    for (const Nest& nest : nests) {
        if (nest.health > 0.0f) {
            const Vec2 push = push_apart(player.pos, nest.pos, kPlayerRadius + kNestRadius);
            player.pos = move_circle(player.pos, push, kPlayerRadius);
        }
    }
    if (input.fire && player.cooldown <= 0.0f) {
        player.cooldown = kFireCooldown;
        fire();
    }
    spawn(dt);
    move_creatures(dt);
    if (player.health <= 0.0f) {
        state = State::lost;
    } else if (nests_left() == 0) {
        state = State::won;
    }
}
