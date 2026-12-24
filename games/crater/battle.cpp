#include "battle.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr float kMaxStep = 0.5f;        // rockets move at most half a cell between checks
constexpr float kRocketRadius = 0.8f;
constexpr float kOwnerSafeSeconds = 0.25f;  // a rocket can't hit its owner right away
constexpr float kMaxAge = 8;
}  // namespace

Battle::Battle(unsigned seed) : rng_(seed) { new_map(); }

// ---- players ------------------------------------------------------------------

void Battle::new_map() {
    terrain_.generate(rng_());
    rockets_.clear();
    respawn_all();
}

void Battle::respawn_all() {
    for (auto& [id, tank] : tanks_) respawn(tank);
}

void Battle::add_player(net::PlayerId id) { respawn(tanks_[id]); }

void Battle::remove_player(net::PlayerId id) { tanks_.erase(id); }

// Drops the tank from the sky at a random place.
void Battle::respawn(Tank& tank) {
    tank = Tank{};
    tank.x = std::uniform_real_distribution<float>(10, Terrain::kWidth - 10)(rng_);
    tank.y = 4;
}

void Battle::drive(net::PlayerId id, float stick_x) {
    if (const auto it = tanks_.find(id); it != tanks_.end()) it->second.stick_x = stick_x;
}

// ---- aiming and firing ------------------------------------------------------------

void Battle::aim(net::PlayerId id, float x, float y) {
    const auto it = tanks_.find(id);
    if (it == tanks_.end()) return;
    Tank& tank = it->second;

    const float pull = std::hypot(x, y);
    if (pull < 0.1f) {  // let go
        if (tank.armed && tank.reload <= 0) fire(id, tank);
        tank.armed = false;
        tank.aim_x = tank.aim_y = 0;
        return;
    }
    const bool was_armed = tank.armed;
    tank.armed = pull >= Rocket::kFullPull;
    tank.aim_x = x;
    tank.aim_y = y;
    if (tank.armed && !was_armed) happenings_.push_back(Armed{id});
}

Rocket Battle::launch(const Tank& tank, float direction_x, float direction_y) {
    Rocket rocket;
    rocket.x = tank.x + direction_x * Tank::kRadius;
    rocket.y = tank.y + direction_y * Tank::kRadius;
    rocket.vx = direction_x * Rocket::kSpeed;
    rocket.vy = direction_y * Rocket::kSpeed;
    return rocket;
}

void Battle::fire(net::PlayerId id, Tank& tank) {
    const float pull = std::hypot(tank.aim_x, tank.aim_y);
    Rocket rocket = launch(tank, tank.aim_x / pull, tank.aim_y / pull);
    rocket.owner = id;
    rockets_.push_back(rocket);
    tank.reload = Rocket::kReloadSeconds;
    happenings_.push_back(Fired{id});
}

// ---- rockets ------------------------------------------------------------------------

bool Battle::move_rocket(Rocket& rocket, float dt) {
    rocket.age += dt;
    rocket.vy += Rocket::kGravity * dt;
    const float distance = std::hypot(rocket.vx, rocket.vy) * dt;
    const int steps = std::max(1, static_cast<int>(std::ceil(distance / kMaxStep)));
    const float step_dt = dt / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i) {
        rocket.x += rocket.vx * step_dt;
        rocket.y += rocket.vy * step_dt;

        bool hit = terrain_.solid(static_cast<int>(std::floor(rocket.x)),
                                  static_cast<int>(std::floor(rocket.y)));
        for (const auto& [id, tank] : tanks_) {
            if (id == rocket.owner && rocket.age < kOwnerSafeSeconds) continue;
            if (std::hypot(rocket.x - tank.x, rocket.y - tank.y) < Tank::kRadius + kRocketRadius) hit = true;
        }
        if (hit) {
            explode(rocket);
            return false;
        }
    }
    // Off the top is fine, it comes back down
    return rocket.age < kMaxAge && rocket.x > -5 && rocket.x < Terrain::kWidth + 5 &&
           rocket.y < Terrain::kHeight + 5;
}

void Battle::explode(const Rocket& rocket) {
    Exploded explosion{rocket.x, rocket.y, {}};

    // Remember some of the ground before it's gone, so the view can throw it around
    const int reach = static_cast<int>(Rocket::kCraterRadius);
    const int cx = static_cast<int>(rocket.x), cy = static_cast<int>(rocket.y);
    for (int y = cy - reach; y <= cy + reach; y += 2) {
        for (int x = cx - reach; x <= cx + reach; x += 2) {
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            if (!terrain_.solid(x, y) || std::hypot(fx - rocket.x, fy - rocket.y) > Rocket::kCraterRadius) continue;
            explosion.chunks.push_back({fx, fy, terrain_.at(x, y)});
        }
    }
    terrain_.disc(rocket.x, rocket.y, Rocket::kCraterRadius, Terrain::kEmpty);
    happenings_.push_back(std::move(explosion));

    // Throw tanks away from the blast. That includes the one who fired: shooting at
    // the ground is how you jump.
    for (auto& [id, tank] : tanks_) {
        const float dx = tank.x - rocket.x, dy = tank.y - rocket.y;
        const float distance = std::hypot(dx, dy);
        if (distance > Rocket::kPushRadius) continue;
        const float strength = 1 - 0.6f * distance / Rocket::kPushRadius;  // closer = harder
        const float push = Rocket::kPushSpeed * strength;
        const bool centred = distance < 0.1f;  // then there's no direction: use "up"
        float vx = (centred ? tank.up_x : dx / distance) * push;
        float vy = (centred ? tank.up_y : dy / distance) * push;
        if (tank.on_ground) {
            // Always lift it off the ground too. A hit from the side would otherwise just
            // slide it along, and it would hold on again immediately.
            const float lift = vx * tank.up_x + vy * tank.up_y;
            const float missing = std::max(0.0f, push * 0.5f - lift);
            vx += tank.up_x * missing;
            vy += tank.up_y * missing;
        }
        tank.on_ground = false;
        tank.vx += vx;
        tank.vy += vy;
        happenings_.push_back(TankHit{id, rocket.owner});
    }
}

// ---- every frame ----------------------------------------------------------------------

void Battle::update(float dt) {
    for (auto& [id, tank] : tanks_) {
        tank.reload = std::max(0.0f, tank.reload - dt);
        update_tank(tank, terrain_, dt);
        if (tank.y > Terrain::kHeight + 10) respawn(tank);  // fell out of the world
    }
    std::erase_if(rockets_, [&](Rocket& rocket) { return !move_rocket(rocket, dt); });
}

std::vector<Happening> Battle::take_happenings() { return std::exchange(happenings_, {}); }
