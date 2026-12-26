// Checks for the map and the rules of BAMBOOM. No window, no phones. Run:
//   ./build/debug/games/bamboom/bamboom_tests

#include <cmath>
#include <iostream>
#include <string>

#include "game.hpp"

using namespace bamboom;

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

constexpr float kDt = 1.0f / 60;

std::vector<Seat> seats(int count) {
    std::vector<Seat> all;
    for (int i = 1; i <= count; ++i) all.push_back({static_cast<net::PlayerId>(i), {}});
    return all;
}

void flick(Game& game, net::PlayerId id, Vec way) {
    game.stick(id, way.x, way.y);
    game.stick(id, 0, 0);
}

// Updates until `done` or for this long. Returns the happenings on the way.
template <class Done>
std::vector<Happening> run(Game& game, float seconds, Done done) {
    std::vector<Happening> all;
    for (float t = 0; t < seconds && !done(); t += kDt) {
        game.update(kDt);
        for (const Happening& happening : game.take_happenings()) all.push_back(happening);
    }
    return all;
}

template <class Kind>
int count(const std::vector<Happening>& all) {
    int number = 0;
    for (const Happening& happening : all) number += std::holds_alternative<Kind>(happening);
    return number;
}

void maps() {
    std::cout << "Maps\n";
    bool connected = true, spawns_free = true;
    for (unsigned seed = 0; seed < 500; ++seed) {
        std::mt19937 rng(seed);
        const Arena arena(rng);
        for (int i = 0; i < 8; ++i) spawns_free = spawns_free && !arena.touch(Arena::spawn(i), rules::kRadius);
        // Spread out from one tile. Bamboo counts as free.
        std::vector<int> todo = {8 * Arena::kWidth + 4};
        std::vector<bool> seen(static_cast<std::size_t>(Arena::kWidth * Arena::kHeight));
        auto blocked = [&](int tile) {
            const Tile kind = arena.at(tile % Arena::kWidth, tile / Arena::kWidth);
            return kind == Tile::Tree || kind == Tile::Mushroom;
        };
        while (blocked(todo[0])) ++todo[0];
        seen[static_cast<std::size_t>(todo[0])] = true;
        int reached = 0, wanted = 0;
        while (!todo.empty()) {
            const int tile = todo.back();
            todo.pop_back();
            ++reached;
            for (const int next : {tile - 1, tile + 1, tile - Arena::kWidth, tile + Arena::kWidth}) {
                if (blocked(next) || seen[static_cast<std::size_t>(next)]) continue;
                seen[static_cast<std::size_t>(next)] = true;
                todo.push_back(next);
            }
        }
        for (int y = 0; y < Arena::kHeight; ++y) {
            for (int x = 0; x < Arena::kWidth; ++x) wanted += !blocked(y * Arena::kWidth + x);
        }
        connected = connected && reached == wanted;
    }
    check(connected, "every place can be reached, on 500 maps");
    check(spawns_free, "nobody starts inside something");
}

void rolling() {
    std::cout << "\nRolling\n";
    Game game(seats(2), 1);
    const Vec start = game.pandas().at(1).at;
    flick(game, 1, {0, -1});
    run(game, rules::kCountdownSeconds - 0.1f, [] { return false; });
    check(length(game.pandas().at(1).at - start) == 0, "nobody moves during the countdown");
    run(game, 0.2f, [] { return false; });
    check(length(game.pandas().at(1).at - start) > 0, "a flick during the countdown starts on GO");
    const Vec way = game.pandas().at(1).way;
    game.stick(1, 0.02f, 0);
    game.stick(1, 0, 0);
    check(game.pandas().at(1).way.x == way.x && game.pandas().at(1).way.y == way.y, "a tap in the middle of the stick does nothing");
    flick(game, 1, {0, 1});
    game.update(kDt);
    flick(game, 1, {1, 0});
    check(game.pandas().at(1).way.x == 1, "a flick while rolling turns at once");
}

// One panda alone rolls around until the bomb gets it.
void bouncing() {
    int bounces = 0, boings = 0, eaten = 0, grown = 0, compared = 0;
    bool never_stops = true, right_speed = true, path_is_right = true;
    float worst = 0;
    for (unsigned seed = 0; seed < 60; ++seed) {
        Game game(seats(1), seed);
        const float angle = 0.1f + static_cast<float>(seed);
        const Vec aim{std::cos(angle), std::sin(angle)};
        game.stick(1, aim.x, aim.y);
        run(game, rules::kCountdownSeconds - 0.05f, [] { return false; });
        const std::vector<Vec> path = game.path(1);
        game.stick(1, 0, 0);
        run(game, 1, [&] { return game.phase() == Phase::Playing; });

        std::size_t along = 0;  // how far on the path it should be
        float rolled = 0;
        while (game.phase() == Phase::Playing && game.pandas().at(1).alive) {
            const Vec before = game.pandas().at(1).at;
            const bool boosted = game.pandas().at(1).boost > 2 * kDt;
            const bool bomb = game.holds_bomb(1);
            game.update(kDt);
            const auto all = game.take_happenings();
            const Panda& panda = game.pandas().at(1);
            if (!panda.alive) break;
            const int hits = count<Bounced>(all) + count<Boinged>(all);
            bounces += count<Bounced>(all);
            boings += count<Boinged>(all);
            eaten += count<BambooEaten>(all);
            grown += count<BambooGrown>(all);
            never_stops = never_stops && panda.rolling && std::abs(length(panda.way) - 1) < 0.001f;
            const float moved = length(panda.at - before);
            if (hits == 0 && !bomb && count<BombGiven>(all) == 0) {
                const float speed = moved / kDt / rules::kSpeed;
                if (boosted) right_speed = right_speed && std::abs(speed - rules::kBoostSpeed) < 0.02f;
                else right_speed = right_speed && speed > 0.98f && speed < rules::kBoostSpeed + 0.02f;
            }
            // The path that was shown: is there a point of it right where the panda is?
            rolled += moved;
            along = static_cast<std::size_t>(rolled / Game::kPathStep);
            if (along + 5 < path.size()) {
                float closest = 100;
                for (const Vec& point : path) closest = std::min(closest, length(point - panda.at));
                worst = std::max(worst, closest);
                ++compared;
            }
        }
    }
    path_is_right = compared > 500 && worst < 0.35f;
    std::cout << "        " << bounces << " bounces off trees, " << boings << " off mushrooms, " << eaten << " bamboo eaten; aiming line off by "
              << worst << " tiles at most\n";
    check(bounces > 100 && boings > 30 && never_stops, "nothing ever stops a panda");
    check(eaten > 50 && right_speed, "bamboo and mushrooms make it faster, a normal bounce keeps the speed");
    check(path_is_right, "it rolls where the aiming line said, also after a bounce");
    check(grown > 0, "bamboo grows back");
}

// Every bomb holder rolls at the nearest panda. `everybody` moves the others too.
void chase(Game& game, std::mt19937& rng) {
    for (const auto& [id, panda] : game.pandas()) {
        if (!panda.alive || !game.holds_bomb(id)) {
            const float angle = std::uniform_real_distribution<float>(0, 6.28f)(rng);
            if (rng() % 40 == 0) flick(game, id, {std::cos(angle), std::sin(angle)});
            continue;
        }
        Vec best{100, 100};
        for (const auto& [other_id, other] : game.pandas()) {
            if (other_id == id || !other.alive || game.holds_bomb(other_id)) continue;
            if (length(other.at - panda.at) < length(best)) best = other.at - panda.at;
        }
        if (rng() % 15 == 0) flick(game, id, best);
    }
}

void rounds() {
    std::cout << "\nThe bomb\n";
    bool one_winner = true, right_number = true, no_tag_back = true, no_double = true, inside = true, ends = true, ghosts_harmless = true;
    int passes = 0, nudges = 0;
    float biggest_turn = 0;
    for (unsigned seed = 0; seed < 100; ++seed) {
        const int players = 2 + static_cast<int>(seed) % 7;
        Game game(seats(players), seed);
        std::mt19937 rng(seed);
        float t = 0, last_pass = -10;
        BombPassed last{};
        int blasts = 0;
        for (; t < 200 && game.phase() != Phase::Winner; t += kDt) {
            chase(game, rng);
            const int alive = game.alive_count();
            const auto before = game.pandas();
            game.update(kDt);
            if (!game.bombs().empty()) {
                right_number = right_number && (static_cast<int>(game.bombs().size()) == (alive >= rules::kTwoBombs ? 2 : 1));
                if (game.bombs().size() == 2) no_double = no_double && game.bombs()[0].holder != game.bombs()[1].holder;
            }
            for (const Bomb& bomb : game.bombs()) ghosts_harmless = ghosts_harmless && game.pandas().at(bomb.holder).alive;
            for (const auto& [id, panda] : game.pandas()) {
                inside = inside && panda.at.x > 1 && panda.at.y > 1 && panda.at.x < Arena::kWidth - 1 && panda.at.y < Arena::kHeight - 1;
            }
            const auto happenings = game.take_happenings();
            std::map<net::PlayerId, int> nudged;  // two ghosts can hit the same panda at once
            for (const Happening& happening : happenings) {
                if (const auto* e = std::get_if<Nudged>(&happening)) ++nudged[e->panda];
            }
            for (const Happening& happening : happenings) {
                if (const auto* e = std::get_if<BombPassed>(&happening)) {
                    ++passes;
                    if (game.bombs().size() == 1 && e->from == last.to && e->to == last.from && t - last_pass < rules::kNoTagBack - 0.05f) no_tag_back = false;
                    last = *e;
                    last_pass = t;
                }
                blasts += std::holds_alternative<Blasted>(happening);
                if (const auto* e = std::get_if<Nudged>(&happening)) {
                    ++nudges;
                    const Panda& panda = game.pandas().at(e->panda);
                    const Vec a = before.at(e->panda).way, b = panda.way;
                    // Only where no wall or other panda can have turned it in the same frame
                    bool alone = !game.arena().touch(panda.at, rules::kRadius + 0.3f);
                    for (const auto& [id, other] : game.pandas()) {
                        alone = alone && (id == e->panda || !other.alive || length(other.at - panda.at) > 2 * rules::kRadius + 0.5f);
                    }
                    if (alone && nudged[e->panda] == 1) biggest_turn = std::max(biggest_turn, std::acos(std::min(1.0f, dot(a, b))));
                }
            }
        }
        ends = ends && game.phase() == Phase::Winner;
        one_winner = one_winner && game.winner() && game.alive_count() == 1 && blasts == players - 1;
    }
    std::cout << "        " << passes << " passes and " << nudges << " ghost nudges in 100 rounds\n";
    check(passes > 100, "touching passes it on");
    check(no_tag_back, "but not straight back");
    check(right_number, "two bombs with six or more pandas, otherwise one");
    check(no_double, "nobody holds two");
    check(ends && one_winner, "every round ends with exactly one panda");
    check(inside, "nobody leaves the map");
    check(ghosts_harmless, "ghosts never get the bomb");
    check(nudges > 0 && biggest_turn > 0 && biggest_turn < rules::kGhostTurn + 0.02f, "and only turn pandas a little");
}

void leaving() {
    std::cout << "\nLeaving\n";
    Game game(seats(3), 5);
    run(game, 20, [&] { return !game.bombs().empty(); });
    game.remove_player(game.bombs().front().holder);
    check(game.bombs().size() == 1 && game.pandas().contains(game.bombs().front().holder), "the bomb moves on when its holder leaves");
    game.remove_player(game.bombs().front().holder);
    check(game.phase() == Phase::Winner && game.winner(), "the last one left wins");
    game.remove_player(*game.winner());
    check(game.phase() == Phase::Over && !game.winner(), "and it ends when everybody is gone");
}

}  // namespace

int main() {
    maps();
    rolling();
    bouncing();
    rounds();
    leaving();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
