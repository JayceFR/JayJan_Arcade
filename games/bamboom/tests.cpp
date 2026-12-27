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
    int with_walls = 0, with_mushrooms = 0;
    for (unsigned seed = 0; seed < 500; ++seed) {
        std::mt19937 rng(seed);
        const Arena arena(rng);
        for (int i = 0; i < 8; ++i) spawns_free = spawns_free && !arena.touch(Arena::spawn(i), rules::kRadius);
        // Spread out from one tile. Bamboo counts as free.
        std::vector<int> todo = {8 * Arena::kWidth + 4};
        std::vector<bool> seen(static_cast<std::size_t>(Arena::kWidth * Arena::kHeight));
        auto blocked = [&](int tile) {
            const Tile kind = arena.at(tile % Arena::kWidth, tile / Arena::kWidth);
            return kind != Tile::Grass && kind != Tile::Bamboo;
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
        int walls = 0, mushrooms = 0;
        for (int y = 0; y < Arena::kHeight; ++y) {
            for (int x = 0; x < Arena::kWidth; ++x) {
                walls += arena.at(x, y) == Tile::Wall;
                mushrooms += arena.at(x, y) == Tile::Mushroom;
            }
        }
        with_walls += walls > 0;
        with_mushrooms += mushrooms > 0;
    }
    std::cout << "        of 500 maps, " << with_walls << " have walls and " << with_mushrooms << " have mushrooms\n";
    check(with_walls == 500 && with_mushrooms == 500, "every map has walls and mushrooms");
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

// Against the straight row of trees at the top, from straight on to nearly along it.
void physics() {
    std::mt19937 rng(1);
    const Arena arena(rng);
    auto rolls_on = [](float pace) { return pace * pace * rules::kSpeed / (2 * rules::kSlowing); };  // tiles until it stops
    bool keeps_along = true, slides = true;
    float straight = 0;
    for (int degrees = 5; degrees <= 90; degrees += 5) {
        const float angle = static_cast<float>(degrees) * 3.14159f / 180;
        Vec at{14, 1 + rules::kRadius - 0.02f}, way{std::cos(angle), -std::sin(angle)};
        const Vec before = way;
        float pace = 1;
        const auto hit = Game::bounce(arena, at, way, pace);
        if (!hit) {
            keeps_along = false;
            continue;
        }
        if (degrees < 30) slides = slides && pace == 1 && way.x > 0.999f;
        if (degrees > 30) keeps_along = keeps_along && std::abs(way.x * pace - before.x) < 0.001f && way.y * pace > 0 && way.y * pace < -before.y * 0.5f;
        if (degrees == 90) straight = rolls_on(pace);
    }
    std::cout << "        straight into a wall: " << straight << " tiles back, off a mushroom: " << rolls_on(rules::kReboundMushroom) << "\n";
    check(slides, "scraping a wall slides along it at full speed");
    check(keeps_along, "otherwise the speed along the wall stays, and little of the rest comes back");
    check(straight > 0.5f && straight < rolls_on(rules::kReboundMushroom) / 2, "straight on it rebounds a little, much less than off a mushroom");
}

// One panda alone, one flick: full speed, a collision, back a little, and it stops.
void rebounding() {
    int compared = 0, eaten = 0, grown = 0;
    bool stops = true, full_speed = true, slows = true, boost = true;
    float worst = 0, shortest = 100, longest = 0;
    for (unsigned seed = 0; seed < 300; ++seed) {
        Game game(seats(1), seed);
        const float angle = 0.1f + static_cast<float>(seed);
        game.stick(1, std::cos(angle), std::sin(angle));
        run(game, rules::kCountdownSeconds - 0.05f, [] { return false; });
        const std::vector<Vec> path = game.path(1);
        game.stick(1, 0, 0);
        run(game, 1, [&] { return game.phase() == Phase::Playing; });

        bool hit = false, special = false;  // special: the bomb or bamboo changed its speed
        float back = 0, last = 100, t = 0;
        for (; t < 6 && game.pandas().at(1).rolling; t += kDt) {
            const Vec before = game.pandas().at(1).at;
            game.update(kDt);
            const auto all = game.take_happenings();
            const Panda& panda = game.pandas().at(1);
            const float moved = length(panda.at - before), speed = moved / kDt / rules::kSpeed;
            eaten += count<BambooEaten>(all);
            if (count<BambooEaten>(all) > 0) boost = boost && panda.boost > 0;
            special = special || panda.boost > 0 || game.holds_bomb(1);
            const bool hits = count<Bounced>(all) + count<Boinged>(all) > 0;
            if (hits) last = 100;
            if (!special && !hits && panda.rolling) {
                if (panda.pace == 1) full_speed = full_speed && std::abs(speed - 1) < 0.02f;
                else slows = slows && speed < last + 0.001f;
                if (panda.pace < 1) last = speed;
            }
            if (hit) back += moved;
            hit = hit || panda.pace < 1;
        }
        stops = stops && hit && !game.pandas().at(1).rolling;
        if (!special) {
            ++compared;
            shortest = std::min(shortest, back);
            longest = std::max(longest, back);
            worst = std::max(worst, length(path.back() - game.pandas().at(1).at));
        }
        if (seed < 40) {
            flick(game, 1, {1, 0.3f});
            grown += count<BambooGrown>(run(game, rules::kRegrow + 3, [] { return false; }));
        }
    }
    std::cout << "        rolls back " << shortest << " to " << longest << " tiles; the ring was off by " << worst << " tiles at most, "
              << compared << " flicks\n";
    check(full_speed, "full speed until a real collision, also while sliding");
    check(slows, "then slower and slower");
    check(stops, "until it stops");
    check(compared > 50 && worst < 0.5f, "exactly where the aiming ring was");
    check(eaten > 50 && boost, "eating bamboo gives a boost");
    check(grown > 0, "and it grows back");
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
    physics();
    rebounding();
    rounds();
    leaving();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
