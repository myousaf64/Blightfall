#pragma once

#include <vector>

// Game logic. It has no SDL or OpenGL code, so ctest covers it without a display.
// Lengths are metres, times are seconds, angles are radians.

// Arena and bodies.
constexpr float kCell = 2.0f;
constexpr float kWallHeight = 3.0f;
constexpr float kEyeHeight = 1.6f;
constexpr float kPlayerRadius = 0.35f;
constexpr float kPitchLimit = 1.5f;

// Balance.
constexpr float kPlayerSpeed = 5.0f;
constexpr float kPlayerHealth = 100.0f;
constexpr float kNestHealth = 300.0f;
constexpr float kCreatureHealth = 40.0f;
constexpr float kFireCooldown = 0.25f;

struct Vec2 { float x, z; };

struct Input {
    float forward, right;  // -1 to 1.
    float yaw_delta, pitch_delta;
    bool fire;
};

enum class State { playing, won, lost };

// Yaw 0 looks along -z. A positive yaw turns right. A positive pitch looks up.
// `hurt` is the time left of the hit flash.
struct Player { Vec2 pos; float yaw, pitch; float health; float cooldown; float hurt; };
struct Nest { Vec2 pos; float health; float spawn_timer; float hurt; };  // Health <= 0: destroyed.
struct Creature { Vec2 pos; float yaw; float health; float attack_timer; float hurt; };

class World {
public:
    World();  // Starts a new game. Assign World() to restart.
    void step(const Input& input, float dt);  // Does nothing when the state is not playing.
    int nests_left() const;

    State state;
    Player player;
    std::vector<Nest> nests;
    std::vector<Creature> creatures;  // Holds only live creatures.
};

// Cell (col, row) covers x from col * kCell and z from row * kCell.
int map_width();
int map_height();
bool is_wall(int col, int row);  // Outside the map is a wall.
