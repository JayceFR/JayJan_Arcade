#pragma once
// One player's tank, and how it moves.
//
// A tank is a circle that sticks to the ground. It drives along the surface in
// any direction, also up walls and upside down. When there is nothing to hold on
// to, it falls until it touches something.

namespace crater {

class Terrain;

struct Tank {
    // All distances are in cells, all speeds in cells per second.
    static constexpr float kRadius = 2.75f;
    static constexpr float kDriveSpeed = 32;
    static constexpr float kGravity = 130;   // added to vy every second
    static constexpr float kMaxFall = 110;
    static constexpr float kAirSteer = 60;   // sideways push while falling
    static constexpr float kMaxAirSpeed = 30;

    float x = 0, y = 0;  // the centre
    float vx = 0, vy = 0;           // only used while falling
    bool on_ground = false;
    float up_x = 0, up_y = -1;      // points away from the ground, length 1
    int direction = 0;              // along the surface: 1 clockwise, -1 the other way, 0 stopped
    float driven = 0;               // total distance, for the rolling treads

    // Set from the player's phone:
    float stick_x = 0, stick_y = 0;  // left stick: only left/right matters
    float aim_x = 0, aim_y = 0;      // right stick: direction, length 0 to 1

    bool armed = false;  // the aim stick is all the way out: letting go fires
    int facing = 1;      // last driving direction: 1 = its own right, -1 = left
};

// Moves the tank forward by dt seconds.
void update_tank(Tank& tank, const Terrain& terrain, float dt);

}  // namespace crater
