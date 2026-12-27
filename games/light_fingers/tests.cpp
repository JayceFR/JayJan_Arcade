// Checks for the map and the rules of LIGHT FINGERS, without a window or phones. Run:
//   ./build/debug/games/light_fingers/light_fingers_tests

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <variant>
#include <vector>

#include "game.hpp"

using namespace light_fingers;

namespace {

constexpr float kDt = 1 / 60.0f;
bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

std::vector<Seat> seats(int count) {
    std::vector<Seat> result;
    for (int i = 0; i < count; ++i) result.push_back({static_cast<net::PlayerId>(i + 1), {}});
    return result;
}

Vec middle(int x, int y) { return {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f}; }

void start(Game& game) {
    while (game.phase() == Phase::Countdown) game.update(kDt);
    game.take_happenings();
}

// Walks a thief somewhere. False: caught on the way, or it took too long.
bool go(Game& game, net::PlayerId id, Vec to, float pull, float seconds, std::vector<Happening>* all = nullptr) {
    for (float t = 0; t < seconds; t += kDt) {
        const Vec at = game.thieves().at(id).at;
        if (length(to - at) < 0.2f) {
            game.stick(id, 0, 0);
            return true;
        }
        const Vec way = game.museum().next_step(at, to, false) - at;
        const float distance = std::max(0.001f, length(way));
        game.stick(id, way.x / distance * pull, way.y / distance * pull);
        game.update(kDt);
        for (const Happening& happening : game.take_happenings()) {
            if (all) all->push_back(happening);
            if (const auto* e = std::get_if<Caught>(&happening); e && e->id == id) return false;
        }
    }
    return false;
}

void maps() {
    std::cout << "Museum\n";
    bool connected = true, symmetric = true;
    for (int map = 0; map < Museum::kMaps; ++map) {
        const Museum museum(map);
        for (int y = 0; y < Museum::kHeight; ++y) {
            for (int x = 0; x < Museum::kWidth; ++x) {
                symmetric = symmetric && museum.at(x, y) == museum.at(Museum::kWidth - 1 - x, y);
                if (museum.at(x, y) != Tile::Floor) continue;
                const Vec from = middle(x, y), step = museum.next_step(from, Museum::kHideout, false);
                connected = connected && length(step - from) > 0.1f;
                const Vec corner = middle(1, 1), way = museum.next_step(from, corner, true);  // a guard
                connected = connected && (!Museum::guards_allowed(x, y) || length(from - corner) < 0.1f || length(way - from) > 0.1f);
            }
        }
    }
    check(connected, "every tile can be reached, by thieves and by guards");
    check(symmetric, "the right half mirrors the left");

    // The fast way to look along a line against the simple one: many points on it
    std::mt19937 rng(1);
    std::uniform_real_distribution<float> along(1, Museum::kWidth - 1), down(1, Museum::kHeight - 1);
    int same = 0, blocked = 0, total = 0;
    const Museum museum(0);
    while (total < 20000) {
        const Vec from = {along(rng), down(rng)}, to = {along(rng), down(rng)};
        if (museum.blocks(static_cast<int>(from.x), static_cast<int>(from.y))) continue;
        ++total;
        bool free = true;
        for (int i = 0; i < 4000 && free; ++i) {
            const Vec point = from + (to - from) * (static_cast<float>(i) / 4000);
            const bool last = std::floor(point.x) == std::floor(to.x) && std::floor(point.y) == std::floor(to.y);
            free = last || !museum.blocks(static_cast<int>(point.x), static_cast<int>(point.y));
        }
        same += free == museum.sees(from, to);
        blocked += !free;
    }
    std::cout << "        " << blocked << " of " << total << " lines are blocked, " << total - same << " judged differently\n";
    check(total - same < total / 500, "walls block the view");
}

void walls() {
    std::cout << "\nWalking\n";
    bool outside = true, guards_outside = true, hideout_free = true;
    int catches = 0;
    for (unsigned seed = 0; seed < 30; ++seed) {
        Game game(seats(8), seed);
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> any(-1, 1);
        int frame = 0;
        while (game.phase() != Phase::Winner) {
            if (frame++ % 40 == 0) for (int id = 1; id <= 8; ++id) game.stick(static_cast<net::PlayerId>(id), any(rng), any(rng));
            game.update(kDt);
            for (const auto& [id, thief] : game.thieves()) outside = outside && length(game.museum().push_out(thief.at, rules::kRadius) - thief.at) < 0.02f;
            for (const Guard& guard : game.guards()) {
                const Tile tile = game.museum().at(guard.at);
                guards_outside = guards_outside && tile != Tile::Wall && tile != Tile::Exhibit;
                hideout_free = hideout_free && Museum::guards_allowed(static_cast<int>(guard.at.x), static_cast<int>(guard.at.y));
            }
            for (const Happening& happening : game.take_happenings()) catches += std::holds_alternative<Caught>(happening);
        }
    }
    std::cout << "        " << catches << " catches\n";
    check(outside, "thieves never end up in a wall");
    check(guards_outside, "guards neither");
    check(hideout_free, "guards stay away from the hideout");
}

void stealing() {
    std::cout << "\nStealing\n";
    int trips = 0, right_money = 0, slower = 0;
    for (unsigned seed = 0; seed < 60; ++seed) {
        Game game(seats(1), seed);
        start(game);
        const Vec target = game.loot()[0].at;
        std::vector<Happening> all;
        if (!go(game, 1, target, 1, 20, &all)) continue;
        const int carried = game.thieves().at(1).carried(), weight = game.thieves().at(1).weight();
        if (carried == 0 || game.thieves().at(1).banked != 0) continue;
        // One second of running now, on the spot where there's room: measure the speed
        const Vec before = game.thieves().at(1).at;
        const Vec way = game.museum().next_step(before, Museum::kHideout, false) - before;
        game.stick(1, way.x / length(way), way.y / length(way));
        game.update(kDt);
        const float speed = length(game.thieves().at(1).at - before) / kDt;
        slower += speed < rules::kRun * (1 - rules::kSlowerPerWeight * static_cast<float>(weight)) + 0.05f;
        if (!go(game, 1, Museum::kHideout, 1, 25)) continue;
        ++trips;
        right_money += game.thieves().at(1).banked >= carried && game.thieves().at(1).sack.empty();
    }
    std::cout << "        " << trips << " trips made it home\n";
    check(trips > 10 && right_money == trips, "money counts once it's in the hideout");
    check(slower >= trips, "a full sack makes slower");
}

void guards() {
    std::cout << "\nGuards\n";
    int noises = 0, early = 0, spotted = 0, dark = 0;
    int heard = 0, caught = 0, dropped = 0, home = 0;
    for (unsigned seed = 0; seed < 60; ++seed) {
        Game game(seats(1), seed);
        start(game);
        float sure = 0;  // how sure the guards can be at most: twice as fast up close, and it fades
        const Vec far = game.guards()[seed % game.guards().size()].at;
        // Tiptoe right up to a guard. No sound, but the light finds them, or the guard's elbow
        for (float t = 0; t < 40; t += kDt) {
            const Thief& thief = game.thieves().at(1);
            const Vec goal = t < 20 ? far : game.guards()[seed % game.guards().size()].at;
            const Vec way = game.museum().next_step(thief.at, goal, false) - thief.at;
            const float distance = std::max(0.001f, length(way));
            game.stick(1, way.x / distance * 0.6f, way.y / distance * 0.6f);
            const std::size_t lying = game.loot().size();
            const int carried = thief.carried();
            const std::size_t pieces = thief.sack.size();
            const Vec at = thief.at;
            const std::vector<Guard> before = game.guards();  // thieves move first, then the guards look
            game.update(kDt);
            const bool back = length(thief.at - at) > 1;  // caught: we can't tell any more
            const bool in_light = back || std::any_of(before.begin(), before.end(), [&](const Guard& g) { return game.light(g, thief.at) > 0; });
            sure = in_light ? sure + 2 * kDt / rules::kNotice : std::max(0.0f, sure - kDt);
            bool stop = false;
            for (const Happening& happening : game.take_happenings()) {
                noises += std::holds_alternative<Noise>(happening);
                heard += std::holds_alternative<Heard>(happening);
                if (std::holds_alternative<Spotted>(happening)) {
                    ++spotted;
                    early += sure < 0.95f;
                    dark += !in_light;
                }
                if (const auto* e = std::get_if<Caught>(&happening)) {
                    ++caught;
                    dropped += e->value == carried && game.loot().size() >= lying + pieces && thief.carried() == 0;
                    home += game.museum().at(thief.at) == Tile::Hideout && thief.stunned > 0;
                    stop = true;
                }
            }
            if (stop) break;
        }
    }
    std::cout << "        spotted " << spotted << " times (" << early << " too early, " << dark << " in the dark), caught " << caught << " times\n";
    check(noises == 0 && heard == 0, "tiptoeing is silent");
    check(spotted > 20 && early == 0 && dark == 0, "a guard only spots who's in the light, and not at once");
    check(caught > 30 && dropped == caught, "whoever is caught drops everything");
    check(home == caught, "and is back at the hideout");

    int investigated = 0, came = 0;
    for (unsigned seed = 0; seed < 60; ++seed) {
        Game game(seats(1), seed);
        start(game);
        std::vector<Happening> all;
        go(game, 1, game.guards()[0].at, 1, 12, &all);
        investigated += std::any_of(all.begin(), all.end(), [](const Happening& h) { return std::holds_alternative<Heard>(h); });
        came += std::any_of(all.begin(), all.end(), [](const Happening& h) { return std::holds_alternative<Noise>(h); });
    }
    std::cout << "        running to a guard was heard in " << investigated << " of 60 games\n";
    check(came == 60 && investigated > 35, "running is heard");
}

void rounds() {
    std::cout << "\nRounds\n";
    Game game(seats(2), 3);
    float seconds = 0;
    while (game.phase() != Phase::Over && seconds < 200) {
        game.update(kDt);
        seconds += kDt;
    }
    check(std::abs(seconds - rules::kCountdownSeconds - rules::kRoundSeconds - rules::kWinnerSeconds) < 0.2f, "a round takes as long as it should");
    check(!game.winner(), "nobody wins without stealing anything");

    bool restocked = true, count = true;
    for (int players = 1; players <= 8; ++players) {
        Game full(seats(players), static_cast<unsigned>(players));
        count = count && static_cast<int>(full.guards().size()) == Game::guards_for(players) && static_cast<int>(full.loot().size()) == Game::loot_for(players);
        for (int i = 0; i < players; ++i) full.remove_player(static_cast<net::PlayerId>(i + 1));
        for (int i = 0; i < 60 * 10; ++i) full.update(kDt);
        restocked = restocked && full.phase() != Phase::Playing && !full.winner();
    }
    check(count, "more thieves, more guards and more loot");
    check(restocked, "the round ends when everybody left");
}

}  // namespace

int main() {
    maps();
    walls();
    stealing();
    guards();
    rounds();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
