#include "game/world.hpp"

#include <algorithm>
#include <cmath>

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
                nests.push_back({centre, kNestHealth, 0.0f, 0.0f});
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

void World::step(const Input& input, float dt) {
    if (state != State::playing) {
        return;
    }
    move_player(player, input, dt);
}
