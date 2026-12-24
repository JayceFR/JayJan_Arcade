// Checks for the terrain and tank movement. No window, no phones. Run:
//   ./build/debug/games/crater/crater_tests

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

#include "battle.hpp"
#include "tank.hpp"
#include "terrain.hpp"

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

constexpr float kDt = 1.0f / 60;

// Closest solid point to the tank's centre.
float distance_to_ground(const Tank& tank, const Terrain& t) {
    float best = 1000;
    for (int y = static_cast<int>(tank.y) - 8; y <= tank.y + 8; ++y) {
        for (int x = static_cast<int>(tank.x) - 8; x <= tank.x + 8; ++x) {
            if (!t.solid(x, y)) continue;
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            best = std::min(best, std::hypot(tank.x - std::clamp(tank.x, fx, fx + 1),
                                             tank.y - std::clamp(tank.y, fy, fy + 1)));
        }
    }
    return best;
}

Tank tank_at(float x, float y) {
    Tank tank;
    tank.x = x;
    tank.y = y;
    return tank;
}

// Runs for a while. Returns how deep the tank ever got into the ground.
// `way` holds the stick: 1 = right, -1 = left.
float run(Tank& tank, const Terrain& t, float seconds, float way = 0) {
    float deepest = 0;
    for (float time = 0; time < seconds; time += kDt) {
        tank.stick_x = way;
        update_tank(tank, t, kDt);
        deepest = std::max(deepest, Tank::kRadius - distance_to_ground(tank, t));
    }
    return deepest;
}

// Drives round (cx, cy) for a while. Returns how many times it went round.
float turns_around(Tank& tank, const Terrain& t, float cx, float cy, float seconds, float way,
                   float& deepest) {
    float total = 0, last = std::atan2(tank.y - cy, tank.x - cx);
    for (float time = 0; time < seconds; time += kDt) {
        deepest = std::max(deepest, run(tank, t, kDt / 2, way));  // one step
        const float now = std::atan2(tank.y - cy, tank.x - cx);
        total += std::remainder(now - last, 6.2831853f);
        last = now;
    }
    return total / 6.2831853f;
}

void grid() {
    std::cout << "\nGrid\n";
    Terrain t;
    t.set(5, 2, '#');
    check(t.solid(5, 2) && !t.solid(4, 2) && !t.solid(5, 3) && !t.solid(2, 5), "set changes one cell");
    t.set(-1, 5, '#');
    t.set(5, Terrain::kHeight, '#');
    check(!t.solid(-1, 5) && !t.solid(Terrain::kWidth - 1, 4) && !t.solid(5, Terrain::kHeight),
          "outside the grid is empty");
}

void driving() {
    std::cout << "\nDriving\n";
    Terrain ring;
    ring.disc(100, 90, 14, '#');
    ring.disc(100, 90, 9.5f, Terrain::kEmpty);

    Tank tank = tank_at(100, 40);
    float deepest = run(tank, ring, 2);
    check(tank.on_ground && std::abs(tank.y + Tank::kRadius - 76) < 0.6f, "falls and lands on top");
    check(tank.up_y < -0.95f, "stands upright on top");

    const float right = turns_around(tank, ring, 100, 90, 10, 1, deepest);
    check(right > 1.5f && tank.on_ground, "holding right goes all the way round, clockwise");

    // Let go and press again at many places round the ring: never a different way
    bool same_way = true;
    for (int i = 0; i < 40; ++i) {
        run(tank, ring, 0.1f);
        if (turns_around(tank, ring, 100, 90, 0.23f, 1, deepest) <= 0) same_way = false;
    }
    for (int i = 0; i < 40; ++i) {
        run(tank, ring, 0.1f);
        if (turns_around(tank, ring, 100, 90, 0.23f, -1, deepest) >= 0) same_way = false;
    }
    check(same_way, "letting go and pressing again never flips the direction");
    const float x = tank.x, y = tank.y;
    run(tank, ring, 1);
    check(std::hypot(tank.x - x, tank.y - y) < 0.1f && tank.on_ground, "stays put when the stick is let go");

    Tank left = tank_at(100, 40);
    run(left, ring, 2);
    check(turns_around(left, ring, 100, 90, 10, -1, deepest) < -1.5f, "holding left goes the other way");

    Tank inside = tank_at(100, 90);
    deepest = std::max(deepest, run(inside, ring, 1));
    check(std::abs(turns_around(inside, ring, 100, 90, 10, 1, deepest)) > 1.5f, "drives round the inside too");

    Terrain bumpy;  // overlapping circles have sharp corners between them
    for (int i = 0; i < 5; ++i) bumpy.disc(80 + 15.0f * static_cast<float>(i), 90, 11, '#');
    Tank climber = tank_at(110, 40);
    run(climber, bumpy, 2);
    check(turns_around(climber, bumpy, 110, 90, 20, 1, deepest) > 1.2f, "gets through the corners between circles");
    check(deepest < 0.35f, "never sinks into the ground");

    Terrain notch;  // two walls meeting in a sharp corner, like the inside of a <
    for (int i = 0; i <= 60; ++i) {
        const float step = static_cast<float>(i);
        notch.disc(100 + step, 90 - step * 0.4f, 4, '#');
        notch.disc(100 + step, 90 + step * 0.4f, 4, '#');
    }
    Tank corner = tank_at(150, 90);
    run(corner, notch, 1);  // lands on the lower wall
    const float sunk = run(corner, notch, 3, -1);
    check(sunk < 0.35f && corner.y < 80, "gets out of a sharp corner");

    ring.disc(tank.x, tank.y, 8, Terrain::kEmpty);  // blow the ground away
    run(tank, ring, 0.1f);
    check(!tank.on_ground, "falls when the ground is gone");
}

void maps() {
    std::cout << "\nMaps (100 seeds)\n";
    Terrain a, b;
    a.generate(1);
    b.generate(2);
    b.generate(1);
    bool same = true;
    for (int y = 0; y < Terrain::kHeight; ++y) {
        for (int x = 0; x < Terrain::kWidth; ++x) same = same && a.at(x, y) == b.at(x, y);
    }
    check(same, "the same seed gives the same map");

    float least = 1, most = 0, deepest = 0;
    int stuck = 0, drivers = 0;
    for (unsigned seed = 0; seed < 100; ++seed) {
        Terrain t;
        t.generate(seed);
        int cells = 0;
        for (int y = 0; y < Terrain::kHeight; ++y) {
            for (int x = 0; x < Terrain::kWidth; ++x) cells += t.solid(x, y);
        }
        const float filled = static_cast<float>(cells) / (Terrain::kWidth * Terrain::kHeight);
        least = std::min(least, filled);
        most = std::max(most, filled);

        // Drop tanks all over the map and let them drive for a while
        for (int i = 0; i < 8; ++i) {
            Tank tank = tank_at(20 + 40.0f * static_cast<float>(i), 5);
            deepest = std::max(deepest, run(tank, t, 3));
            if (!tank.on_ground) continue;  // fell between the shapes
            ++drivers;
            const float way = i % 2 ? 1 : -1;
            const float before = tank.driven;
            deepest = std::max(deepest, run(tank, t, 4, way));
            const float x = tank.x, y = tank.y;
            deepest = std::max(deepest, run(tank, t, 0.5f, way));
            if (std::abs(tank.driven - before) < 60 || std::hypot(tank.x - x, tank.y - y) < 2) ++stuck;
        }
    }
    std::cout << "        ground: " << least * 100 << "% to " << most * 100 << "%, tanks that landed: "
              << drivers << "/800, stuck: " << stuck << ", deepest: " << deepest << "\n";
    check(least > 0.08f && most < 0.5f, "a good mix of ground and space");
    check(drivers > 500, "most tanks find something to land on");
    check(stuck == 0, "no tank gets stuck");
    check(deepest < 0.35f, "no tank ever sinks into the ground");
}

}  // namespace

// Has access to Battle's insides (see `friend` in battle.hpp).
struct BattleTest {
    // One player standing on a thin floor.
    static Battle on_floor(int thickness) {
        Battle b(1);
        b.terrain_ = Terrain{};
        for (int x = 0; x < Terrain::kWidth; ++x) {
            for (int y = 120; y < 120 + thickness; ++y) b.terrain_.set(x, y, '#');
        }
        b.add_player(1);
        place(b, 1, 100, 110);
        wait(b, 1);
        return b;
    }
    static void place(Battle& b, net::PlayerId id, float x, float y) {
        b.tanks_[id] = Tank{};
        b.tanks_[id].x = x;
        b.tanks_[id].y = y;
    }
    static void wait(Battle& b, float seconds) {
        for (float t = 0; t < seconds; t += kDt) b.update(kDt);
    }

    static void aiming() {
        std::cout << "\nAiming\n";
        Battle b = on_floor(10);
        b.aim(1, 0.6f, 0);
        b.aim(1, 0, 0);
        check(b.rockets().empty(), "letting go halfway doesn't fire");
        b.aim(1, 1, 0);
        b.aim(1, 0.5f, 0);
        b.aim(1, 0, 0);
        check(b.rockets().empty(), "pulling back first cancels");
        b.aim(1, 0.5f, 0);
        b.aim(1, 0.7f, -0.7f);
        check(b.rockets().empty(), "holding it at the end only aims");
        b.aim(1, 0, 0);
        check(b.rockets().size() == 1 && b.rockets()[0].vx > 0 && b.rockets()[0].vy < 0,
              "all the way and letting go fires where it pointed");
        b.aim(1, 1, 0);
        b.aim(1, 0, 0);
        check(b.rockets().size() == 1, "can't fire again while reloading");
        wait(b, Rocket::kReloadSeconds + 0.1f);
        const auto before = b.rockets().size();
        b.aim(1, 1, 0);
        b.aim(1, 0, 0);
        check(b.rockets().size() == before + 1, "can fire again after that");
    }

    static void rockets() {
        std::cout << "\nRockets\n";
        Battle b = on_floor(1);  // one cell thick, and rockets move almost 2 cells a frame
        Rocket rocket;
        rocket.owner = 1;
        rocket.x = 200.3f;
        rocket.y = 60;
        rocket.vy = 300;
        b.rockets_.push_back(rocket);
        wait(b, 0.5f);
        check(b.rockets().empty() && !b.terrain().solid(200, 120), "never flies through a thin wall");
        check(b.terrain().solid(210, 120) && b.terrain().solid(190, 120), "leaves a crater of the right size");

        Battle jump = on_floor(20);
        const float floor_y = jump.tanks().at(1).y;
        jump.aim(1, 0, 1);
        jump.aim(1, 0, 0);
        float highest = floor_y;
        for (int i = 0; i < 90; ++i) {
            jump.update(kDt);
            highest = std::min(highest, jump.tanks().at(1).y);
        }
        std::cout << "        rocket jump height: " << floor_y - highest << " cells\n";
        check(floor_y - highest > 20 && floor_y - highest < 60, "shooting at the ground makes you jump");
        wait(jump, 2);
        check(jump.tanks().at(1).on_ground, "and you land again");

        Battle duel = on_floor(20);
        duel.add_player(2);
        place(duel, 2, 160, 110);
        wait(duel, 1);
        duel.take_happenings();
        const float x = duel.tanks().at(2).x;
        duel.aim(1, 0.99f, -0.14f);
        duel.aim(1, 0, 0);
        wait(duel, 0.8f);
        bool was_hit = false, hit_self = false;
        for (const Happening& h : duel.take_happenings()) {
            if (const auto* hit = std::get_if<TankHit>(&h)) (hit->id == 2 ? was_hit : hit_self) = true;
        }
        check(was_hit && !hit_self && duel.tanks().at(2).x > x + 3, "hits another tank and throws it away");
    }

    // Eight players firing everywhere for a minute, on several maps.
    static void chaos() {
        std::cout << "\nChaos (8 players, 10 maps)\n";
        float deepest = 0;
        std::size_t explosions = 0;
        bool valid = true;
        for (unsigned seed = 0; seed < 10; ++seed) {
            std::mt19937 rng(seed);
            std::uniform_real_distribution<float> any(-1, 1);
            Battle b(seed);
            for (net::PlayerId id = 1; id <= 8; ++id) b.add_player(id);
            for (int frame = 0; frame < 60 * 60; ++frame) {
                for (net::PlayerId id = 1; id <= 8; ++id) {
                    if ((frame + static_cast<int>(id) * 7) % 50 != 0) continue;
                    const float angle = any(rng) * 3.14159f;
                    b.drive(id, any(rng) > 0 ? 1.0f : -1.0f);
                    b.aim(id, std::cos(angle), std::sin(angle));
                    b.aim(id, 0, 0);
                }
                b.update(kDt);
                for (const Happening& h : b.take_happenings()) explosions += std::holds_alternative<Exploded>(h);
                for (const auto& [id, tank] : b.tanks()) {
                    valid = valid && std::isfinite(tank.x) && std::isfinite(tank.y);
                    if (frame % 5 == 0) deepest = std::max(deepest, Tank::kRadius - distance_to_ground(tank, b.terrain()));
                }
            }
        }
        std::cout << "        explosions: " << explosions << ", deepest: " << deepest << "\n";
        check(valid && explosions > 1000, "everything keeps working");
        check(deepest < 0.6f, "nobody gets blown into the ground");
    }
};

int main() {
    grid();
    driving();
    maps();
    BattleTest::aiming();
    BattleTest::rockets();
    BattleTest::chaos();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
