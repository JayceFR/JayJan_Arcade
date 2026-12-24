#include "battle.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace crater {

namespace {
constexpr float kMaxStep = 0.5f;        // rockets move at most half a cell between checks
constexpr float kRocketRadius = 0.8f;
constexpr float kOwnerSafeSeconds = 0.25f;  // a rocket can't hit its owner right away
constexpr float kMaxAge = 8;
constexpr float kMaxThrow = 150;        // fastest a tank can be thrown
}  // namespace

// ---- players ------------------------------------------------------------------

Battle::Battle(const std::vector<Seat>& seats, unsigned seed) : rng_(seed), solo_(seats.size() == 1) {
    terrain_.generate(rng_());
    for (const Seat& seat : seats) players_[seat.id].look = seat.look;
    for (auto& [id, player] : players_) drop_in(player);
    enter(Phase::Countdown);
}

void Battle::remove_player(net::PlayerId id) {
    players_.erase(id);
    if (winner_ == id) winner_.reset();
    if (players_.empty()) enter(Phase::Over);
    if (phase_ == Phase::Playing) check_winner();
}

// Drops the tank from the sky, above some ground and far from the others.
void Battle::drop_in(Player& player) {
    std::uniform_real_distribution<float> anywhere(10, Terrain::kWidth - 10);
    float best_x = Terrain::kWidth / 2.0f, best_distance = -1;
    for (int i = 0; i < 60; ++i) {
        const float x = anywhere(rng_);
        bool ground = false;  // not too far down, or the lava gets there first
        for (int y = 0; y < Terrain::kHeight * 3 / 4 && !ground; ++y) ground = terrain_.solid(static_cast<int>(x), y);
        if (!ground) continue;
        float distance = 1000;
        for (const auto& [id, other] : players_) {
            if (&other != &player && other.alive) distance = std::min(distance, std::abs(other.tank.x - x));
        }
        if (distance > best_distance) {
            best_distance = distance;
            best_x = x;
        }
    }
    player.tank = Tank{};
    player.tank.x = best_x;
    player.tank.y = 4;
    player.alive = true;
}

// ---- rounds ---------------------------------------------------------------------

void Battle::enter(Phase phase) {
    phase_ = phase;
    phase_t_ = 0;
    happenings_.push_back(PhaseChanged{phase});
}

int Battle::alive_count() const {
    return static_cast<int>(
        std::count_if(players_.begin(), players_.end(), [](const auto& entry) { return entry.second.alive; }));
}

void Battle::check_winner() {
    const int alive = alive_count();
    if (alive > (solo_ ? 0 : 1)) return;
    for (const auto& [id, player] : players_) {
        if (player.alive) winner_ = id;
    }
    enter(Phase::Winner);
}

void Battle::die(net::PlayerId id, Player& player) {
    player.alive = false;
    player.hearts = 0;
    happenings_.push_back(Died{id, player.tank.x, player.tank.y});
}

// ---- controls ---------------------------------------------------------------------

void Battle::drive(net::PlayerId id, float stick_x) {
    if (const auto it = players_.find(id); it != players_.end()) it->second.tank.stick_x = stick_x;
}

void Battle::aim(net::PlayerId id, float x, float y) {
    const auto it = players_.find(id);
    if (it == players_.end() || !it->second.alive) return;
    Player& player = it->second;
    Tank& tank = player.tank;

    const float pull = std::hypot(x, y);
    if (pull < 0.1f) {  // let go
        if (tank.armed && player.shots > 0 && phase_ == Phase::Playing) fire(id, player);
        tank.armed = false;
        tank.aim_x = tank.aim_y = 0;
        return;
    }
    const bool was_armed = tank.armed;
    tank.armed = pull >= rules::kFullPull;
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

void Battle::fire(net::PlayerId id, Player& player) {
    Tank& tank = player.tank;
    const float pull = std::hypot(tank.aim_x, tank.aim_y);
    const float dx = tank.aim_x / pull, dy = tank.aim_y / pull;
    Rocket rocket = launch(tank, dx, dy);
    rocket.owner = id;
    rockets_.push_back(rocket);
    if (player.shots == rules::kShots) player.reload = rules::kReloadSeconds;
    --player.shots;

    // In the air, firing kicks the tank the other way. So shots can be chained to fly.
    if (!tank.on_ground) {
        // First stop any movement towards the shot, or the kick is wasted on braking
        const float towards = std::max(0.0f, tank.vx * dx + tank.vy * dy);
        tank.vx -= dx * (towards + rules::kRecoil);
        tank.vy -= dy * (towards + rules::kRecoil);
    }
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
        for (const auto& [id, player] : players_) {
            if (!player.alive || (id == rocket.owner && rocket.age < kOwnerSafeSeconds)) continue;
            if (std::hypot(rocket.x - player.tank.x, rocket.y - player.tank.y) < Tank::kRadius + kRocketRadius) hit = true;
        }
        if (hit) {
            explode(rocket);
            return false;
        }
    }
    // Off the top is fine, it comes back down
    return rocket.age < kMaxAge && rocket.y < lava_ + 2 && rocket.x > -5 && rocket.x < Terrain::kWidth + 5;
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
    for (auto& [id, player] : players_) {
        if (!player.alive) continue;
        Tank& tank = player.tank;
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
        const float speed = std::hypot(tank.vx, tank.vy);
        if (speed > kMaxThrow) {  // several blasts at once shouldn't shoot it off the map
            tank.vx *= kMaxThrow / speed;
            tank.vy *= kMaxThrow / speed;
        }

        // Your own rockets only throw you, they don't hurt
        if (id == rocket.owner || distance > Rocket::kHurtRadius || player.safe > 0) continue;
        if (phase_ != Phase::Playing) continue;
        --player.hearts;
        player.safe = rules::kSafeSeconds;
        happenings_.push_back(HeartLost{id});
        if (player.hearts <= 0) die(id, player);
    }
}

// ---- every frame ----------------------------------------------------------------------

void Battle::update_player(net::PlayerId id, Player& player, float dt) {
    player.safe = std::max(0.0f, player.safe - dt);

    // Shots come back one at a time
    if (player.shots < rules::kShots) {
        player.reload -= dt;
        if (player.reload <= 0) {
            ++player.shots;
            player.reload = rules::kReloadSeconds;
        }
    }

    Tank& tank = player.tank;
    if (phase_ == Phase::Countdown) {  // land, but don't drive off yet
        const float stick = std::exchange(tank.stick_x, 0.0f);
        update_tank(tank, terrain_, dt);
        tank.stick_x = stick;
        if (tank.y > lava_) drop_in(player);  // missed the ground: try again
        return;
    }
    update_tank(tank, terrain_, dt);
    if (phase_ == Phase::Playing && tank.y + Tank::kRadius * 0.5f > lava_) die(id, player);
}

void Battle::update(float dt) {
    phase_t_ += dt;

    if (phase_ == Phase::Playing && phase_t_ > rules::kLavaDelay) {
        lava_ = std::max(rules::kLavaTop, lava_ - rules::kLavaSpeed * dt);
    }
    for (auto& [id, player] : players_) {
        if (player.alive) update_player(id, player, dt);
    }
    std::erase_if(rockets_, [&](Rocket& rocket) { return !move_rocket(rocket, dt); });

    switch (phase_) {
        case Phase::Countdown:
            if (phase_t_ >= rules::kCountdownSeconds) enter(Phase::Playing);
            break;
        case Phase::Playing: check_winner(); break;
        case Phase::Winner:
            if (phase_t_ >= rules::kWinnerSeconds) enter(Phase::Over);
            break;
        case Phase::Over: break;
    }
}

std::vector<Happening> Battle::take_happenings() { return std::exchange(happenings_, {}); }

}  // namespace crater
