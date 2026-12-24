#include "tank.hpp"

#include <algorithm>
#include <cmath>

#include "terrain.hpp"

namespace crater {

namespace {

constexpr float kReach = 1.6f;      // how far the treads can hold on across a gap
constexpr float kMaxStep = 0.5f;    // move at most this far before checking the ground again
constexpr float kStickDeadZone = 0.2f;

struct Ground {
    float distance = 1000;    // from the tank's centre to the closest solid point
    float x = 0, y = 0;       // that point
    float away_x = 0, away_y = 0;  // average direction away from nearby ground
};

// Looks at every cell close to the tank.
Ground look_at_ground(const Tank& tank, const Terrain& terrain) {
    constexpr float kLook = Tank::kRadius + 3;
    Ground ground;
    for (int cy = static_cast<int>(std::floor(tank.y - kLook)); cy <= tank.y + kLook; ++cy) {
        for (int cx = static_cast<int>(std::floor(tank.x - kLook)); cx <= tank.x + kLook; ++cx) {
            if (!terrain.solid(cx, cy)) continue;
            // The point of this 1 x 1 cell that is closest to the tank
            const float left = static_cast<float>(cx), top = static_cast<float>(cy);
            const float px = std::clamp(tank.x, left, left + 1);
            const float py = std::clamp(tank.y, top, top + 1);
            const float distance = std::hypot(tank.x - px, tank.y - py);
            if (distance < ground.distance) {
                ground.distance = distance;
                ground.x = px;
                ground.y = py;
            }
            // Averaging many cells makes a smooth slope out of the square corners.
            // Closer cells count more.
            const float dx = tank.x - (left + 0.5f), dy = tank.y - (top + 0.5f);
            const float d = std::max(0.1f, std::hypot(dx, dy));
            const float weight = std::max(0.0f, kLook - d);
            ground.away_x += dx / d * weight;
            ground.away_y += dy / d * weight;
        }
    }
    return ground;
}

// Turns the tank so its treads face the ground.
void face_ground(Tank& tank, const Ground& ground, float amount) {
    const float length = std::hypot(ground.away_x, ground.away_y);
    if (length < 0.01f) return;
    const float x = tank.up_x + (ground.away_x / length - tank.up_x) * amount;
    const float y = tank.up_y + (ground.away_y / length - tank.up_y) * amount;
    const float new_length = std::hypot(x, y);
    if (new_length < 0.01f) return;
    tank.up_x = x / new_length;
    tank.up_y = y / new_length;
}

// Moves the tank so it exactly touches the ground: out of it if it's too deep,
// towards it if there is a small gap. Returns false if it doesn't fit here.
bool settle(Tank& tank, const Terrain& terrain) {
    for (int i = 0; i < 10; ++i) {  // pushing out of one wall can push into another
        const Ground ground = look_at_ground(tank, terrain);
        const float gap = ground.distance - Tank::kRadius;
        if (std::abs(gap) < 0.02f || gap > kReach) return true;
        if (ground.distance < 0.01f) return false;  // centre inside the ground
        tank.x -= (tank.x - ground.x) / ground.distance * gap;
        tank.y -= (tank.y - ground.y) / ground.distance * gap;
    }
    return look_at_ground(tank, terrain).distance > Tank::kRadius - 0.3f;
}

// Right is always the TANK's right, left is always its left, however it is turned.
// So holding one direction goes all the way round a shape, and letting go and
// pressing again halfway never changes which way it goes.
void choose_direction(Tank& tank) {
    tank.direction = 0;
    if (tank.stick_x > kStickDeadZone) tank.direction = 1;
    if (tank.stick_x < -kStickDeadZone) tank.direction = -1;
    if (tank.direction != 0) tank.facing = tank.direction;
}

void drive(Tank& tank, const Terrain& terrain, float distance) {
    const float old_x = tank.x, old_y = tank.y;
    const float way = static_cast<float>(tank.direction);

    // Normally straight along the surface works. In a sharp corner that only pushes
    // into the next wall, so then try turning away from the ground, more and more,
    // until the tank gets onto that wall.
    for (const float degrees : {0.0f, 35.0f, 70.0f}) {
        const float angle = degrees * 3.14159265f / 180;
        const float along = std::cos(angle) * way, away = std::sin(angle);
        tank.x = old_x + (-tank.up_y * along + tank.up_x * away) * distance;
        tank.y = old_y + (tank.up_x * along + tank.up_y * away) * distance;
        const bool fits = settle(tank, terrain);
        if (fits && std::hypot(tank.x - old_x, tank.y - old_y) > distance * 0.4f) {
            tank.driven += way * distance;
            return;
        }
    }
    tank.x = old_x;  // no way through
    tank.y = old_y;
}

}  // namespace

void update_tank(Tank& tank, const Terrain& terrain, float dt) {
    choose_direction(tank);

    if (!tank.on_ground) {
        tank.vy = std::min(tank.vy + Tank::kGravity * dt, Tank::kMaxFall);
        if (std::abs(tank.vx) < Tank::kMaxAirSpeed || tank.vx * tank.stick_x < 0) {
            tank.vx += tank.stick_x * Tank::kAirSteer * dt;
        }
    }
    const float push = std::min(1.0f, std::hypot(tank.stick_x, tank.stick_y));
    const float speed = tank.on_ground ? Tank::kDriveSpeed * push : std::hypot(tank.vx, tank.vy);

    // Many small steps instead of one big one, so nothing is ever skipped over.
    const int steps = std::max(1, static_cast<int>(std::ceil(speed * dt / kMaxStep)));
    const float step_dt = dt / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        if (tank.on_ground) {
            if (tank.direction != 0) drive(tank, terrain, speed * step_dt);
        } else {
            tank.x += tank.vx * step_dt;
            tank.y += tank.vy * step_dt;
        }

        // The sides of the world are walls (but there's nothing to hold on to)
        tank.x = std::clamp(tank.x, Tank::kRadius, Terrain::kWidth - Tank::kRadius);

        const Ground ground = look_at_ground(tank, terrain);
        // Only land when moving towards the ground. Otherwise a tank thrown up by an
        // explosion would grab the ground again before it got away.
        const bool approaching =
            tank.vx * (ground.x - tank.x) + tank.vy * (ground.y - tank.y) > 0;
        if (!tank.on_ground && approaching && ground.distance <= Tank::kRadius) {  // landed
            tank.on_ground = true;
            tank.vx = tank.vy = 0;
            settle(tank, terrain);
            face_ground(tank, ground, 1);
            break;  // `speed` was the falling speed: drive from the next frame on
        }
        if (tank.on_ground) {
            if (ground.distance > Tank::kRadius + kReach) {  // the ground is gone
                tank.on_ground = false;
                break;
            }
            face_ground(tank, ground, 0.35f);
        }
    }

    if (!tank.on_ground) {  // turn upright in the air
        Ground below;
        below.away_y = -1;
        face_ground(tank, below, std::min(1.0f, dt * 6));
    }
}

}  // namespace crater
