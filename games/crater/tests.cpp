// Checks for the terrain and tank movement. No window, no phones. Run:
//   ./build/debug/games/crater/crater_tests

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

#include "battle.hpp"
#include "tank.hpp"
#include "terrain.hpp"

namespace crater {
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
        tank.steer = way;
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
    // Players 1, 2, ... count
    static std::vector<Seat> seats(net::PlayerId count) {
        std::vector<Seat> all;
        for (net::PlayerId id = 1; id <= count; ++id) all.push_back({id, {}});
        return all;
    }
    // Player 1 in the middle of a round, standing on a floor. Player 2 stands far away.
    static Battle on_floor(int thickness) {
        Battle b(seats(2), 1);
        b.terrain_ = Terrain{};
        for (int x = 0; x < Terrain::kWidth; ++x) {
            for (int y = 120; y < 120 + thickness; ++y) b.terrain_.set(x, y, '#');
        }
        wait(b, rules::kCountdownSeconds + 0.1f);
        place(b, 1, 100, 110);
        place(b, 2, 300, 110);
        wait(b, 1);
        b.take_happenings();
        return b;
    }
    static void place(Battle& b, net::PlayerId id, float x, float y) {
        b.players_[id].tank = Tank{};
        b.players_[id].tank.x = x;
        b.players_[id].tank.y = y;
    }
    static const Tank& tank(const Battle& b, net::PlayerId id) { return b.players().at(id).tank; }
    static void shoot(Battle& b, net::PlayerId id, float x, float y) {
        b.aim(id, x, y);
        b.aim(id, 0, 0);
    }
    // Player 1 hits player 2, who is put 40 cells away.
    static void hit_player_2(Battle& b) {
        place(b, 1, 100, 110);
        place(b, 2, 140, 110);
        wait(b, 1);
        shoot(b, 1, 1, 0);
        wait(b, 0.6f);
    }
    static void wait(Battle& b, float seconds) {
        for (float t = 0; t < seconds; t += kDt) b.update(kDt);
    }

    static void aiming() {
        std::cout << "\nAiming\n";
        Battle b = on_floor(10);
        b.aim(1, 0, 0);
        check(b.rockets().empty(), "letting go without aiming does nothing");
        b.aim(1, 1, 0);
        b.aim(1, 0.7f, -0.7f);
        check(b.rockets().empty(), "holding it only aims");
        b.aim(1, 0, 0);
        check(b.rockets().size() == 1 && b.rockets()[0].vx > 0 && b.rockets()[0].vy < 0,
              "letting go fires where it pointed");
        b.aim(1, -0.1f, 0);
        b.aim(1, 0, 0);
        check(b.rockets().size() == 2 && b.rockets()[1].vx == -Rocket::kSpeed, "a tiny pull fires just as hard");
        b.aim(1, 0, -1);
        b.aim(1, 0.01f, 0.01f);
        b.aim(1, 0, 0);
        check(b.rockets().size() == 3 && b.rockets()[2].vy < 0, "back in the middle it keeps the last direction");

        Battle c = on_floor(10);
        for (int i = 0; i < 5; ++i) shoot(c, 1, 0, -1);
        check(c.rockets().size() == 3 && c.players().at(1).shots == 0, "three shots right after each other, not more");
        wait(c, rules::kReloadSeconds + 0.1f);
        check(c.players().at(1).shots == 1, "one comes back after a while");
        wait(c, rules::kReloadSeconds * 2);
        check(c.players().at(1).shots == 3, "then the others, one at a time");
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
        const float floor_y = tank(jump, 1).y;
        jump.aim(1, 0, 1);
        jump.aim(1, 0, 0);
        float highest = floor_y;
        for (int i = 0; i < 90; ++i) {
            jump.update(kDt);
            highest = std::min(highest, tank(jump, 1).y);
        }
        std::cout << "        rocket jump height: " << floor_y - highest << " cells\n";
        check(floor_y - highest > 20 && floor_y - highest < 60, "shooting at the ground makes you jump");
        wait(jump, 2);
        check(tank(jump, 1).on_ground, "and you land again");

        // From high up, fire down again and again: each shot kicks the tank up
        Battle fall = on_floor(20), fly = on_floor(20);
        place(fall, 1, 100, 30);
        place(fly, 1, 100, 30);
        for (int i = 0; i < 3; ++i) {
            shoot(fly, 1, 0, 1);
            wait(fly, 0.25f);
            wait(fall, 0.25f);
        }
        check(tank(fly, 1).y < tank(fall, 1).y - 20, "chained shots keep you in the air");
        check(fly.players().at(1).hearts == 3 && jump.players().at(1).hearts == 3, "your own rockets don't hurt you");
    }

    static void rounds() {
        std::cout << "\nRounds\n";
        Battle early(seats(8), 3);
        shoot(early, 3, 1, 0);
        check(early.phase() == Phase::Countdown && early.rockets().empty(), "no shooting during the countdown");

        Battle b = on_floor(20);
        const float x = 140;
        hit_player_2(b);
        check(b.players().at(2).hearts == 2 && tank(b, 2).x > x + 3, "a hit costs a heart and throws you away");
        hit_player_2(b);
        check(b.players().at(2).hearts == 1 && b.phase() == Phase::Playing, "two hits: still in");
        hit_player_2(b);
        check(!b.players().at(2).alive && b.phase() == Phase::Winner && b.winner() == net::PlayerId{1},
              "three hits: out, and the last one standing wins");
        wait(b, rules::kWinnerSeconds + 0.1f);
        check(b.phase() == Phase::Over && b.winner() == net::PlayerId{1}, "then the round is over");

        Battle quick = on_floor(20);
        place(quick, 2, 130, 110);
        wait(quick, 1);
        for (int i = 0; i < 2; ++i) shoot(quick, 1, 1, 0);
        wait(quick, 0.6f);
        check(quick.players().at(2).hearts == 2, "two rockets at the same moment cost one heart");

        Battle hole = on_floor(20);
        hole.terrain_ = Terrain{};
        place(hole, 2, 300, 10);
        place(hole, 1, 100, 100);
        wait(hole, 1.2f);
        check(!hole.players().at(1).alive && hole.winner() == net::PlayerId{2}, "falling off the map is the end");

        Battle lava = on_floor(20);
        wait(lava, rules::kLavaDelay + (rules::kLavaStart - 120) / rules::kLavaSpeed + 5);
        check(lava.phase() == Phase::Winner && !lava.winner(), "the lava gets everyone in the end: a draw");

        Battle late = on_floor(20);
        late.remove_player(2);
        check(late.phase() == Phase::Winner && late.winner() == net::PlayerId{1}, "if the others leave you win");
        late.remove_player(1);
        check(late.phase() == Phase::Over && !late.winner(), "it stops when everybody has left");
    }

    // Whole rounds with eight players firing everywhere, on several maps.
    static void chaos() {
        std::cout << "\nWhole rounds (8 random players, 30 maps)\n";
        float deepest = 0, shortest = 1000, longest = 0;
        int missed_landing = 0, finished = 0;
        for (unsigned seed = 0; seed < 30; ++seed) {
            std::mt19937 rng(seed);
            std::uniform_real_distribution<float> any(-1, 1);
            Battle b(seats(8), seed);
            wait(b, rules::kCountdownSeconds - 0.05f);
            for (const auto& [id, player] : b.players()) missed_landing += !player.tank.on_ground;
            float seconds = 0;
            for (int frame = 0; b.phase() != Phase::Winner && frame < 60 * 200; ++frame) {
                for (net::PlayerId id = 1; id <= 8; ++id) {
                    if ((frame + static_cast<int>(id) * 7) % 50 != 0) continue;
                    const float angle = any(rng) * 3.14159f;
                    b.drive(id, any(rng) > 0 ? 1 : -1);
                    shoot(b, id, std::cos(angle), std::sin(angle));
                }
                b.update(kDt);
                seconds += kDt;
                for (const auto& [id, player] : b.players()) {
                    if (player.alive && frame % 5 == 0) deepest = std::max(deepest, Tank::kRadius - distance_to_ground(player.tank, b.terrain()));
                }
            }
            finished += b.phase() == Phase::Winner;
            shortest = std::min(shortest, seconds);
            longest = std::max(longest, seconds);
        }
        std::cout << "        rounds took " << shortest << " to " << longest << " s, deepest: " << deepest << "\n";
        check(finished == 30, "every round ends");
        check(missed_landing == 0, "everyone has landed when the countdown ends");
        check(deepest < 0.6f, "nobody gets blown into the ground");
    }
};

}  // namespace crater

int main() {
    using namespace crater;
    grid();
    driving();
    maps();
    BattleTest::aiming();
    BattleTest::rockets();
    BattleTest::rounds();
    BattleTest::chaos();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
