// Checks for the rules of HOOK & HOPE. No window, no phones. Run:
//   ./build/debug/games/hook_hope/hook_hope_tests

#include <cmath>
#include <iostream>
#include <string>

#include "game.hpp"

using namespace hook_hope;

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

template <class Kind>
int count(const std::vector<Happening>& all) {
    int number = 0;
    for (const Happening& happening : all) number += std::holds_alternative<Kind>(happening);
    return number;
}

// `put_there`: the only creature in the sea, always at the same place until it's caught
std::vector<Happening> run(Game& game, float seconds, std::optional<Creature> put_there = std::nullopt) {
    std::vector<Happening> all;
    for (float t = 0; t < seconds; t += kDt) {
        game.empty_sea();
        const Fisher& fisher = game.fishers().begin()->second;
        if (put_there && !fisher.hooked && fisher.caught == 0) game.put(*put_there);
        game.update(kDt);
        for (const Happening& happening : game.take_happenings()) all.push_back(happening);
    }
    return all;
}

Game started(int players) {
    Game game(seats(players), 1);
    run(game, rules::kCountdownSeconds + 0.05f);
    return game;
}

Creature at(const Game& game, Kind kind, float depth, int weight) {
    return {-1, kind, game.fishers().at(1).x, depth, 0, depth, weight};
}

void hooks() {
    std::cout << "Hooks\n";
    {
        Game game(seats(1), 1);
        game.button(1, true);
        run(game, 1);
        check(game.fishers().at(1).depth == 0, "nothing moves during the countdown");
    }
    Game game = started(1);
    game.button(1, true);
    run(game, 1);
    check(std::abs(game.fishers().at(1).depth - rules::kSink) < 0.5f, "holding lets the hook sink");
    run(game, 5);
    check(game.fishers().at(1).depth < rules::kDepth, "down to the ground and no further");
    game.button(1, false);
    run(game, 0.5f);
    check(game.fishers().at(1).depth < rules::kDepth - 5, "letting go brings it up");
    run(game, 3);
    check(game.fishers().at(1).depth == 0, "back to the boat");

    game = started(1);
    const Creature tuna = at(game, Kind::Tuna, 8, 70);
    game.button(1, true);
    auto all = run(game, 1.2f, tuna);
    check(count<Hooked>(all) == 0, "the hook doesn't catch anything on the way down");
    game.button(1, false);
    all = run(game, 0.5f, tuna);
    check(count<Hooked>(all) == 1, "but it does on the way up");
    game.button(1, true);
    all = run(game, 2, tuna);
    check(count<Landed>(all) == 1 && game.fishers().at(1).weight == 70, "a caught fish comes up even if the button is held");

    game = started(1);
    const Creature jelly = at(game, Kind::Jelly, 8, 0);
    game.button(1, true);
    run(game, 1.2f, jelly);
    game.button(1, false);
    all = run(game, 0.5f, jelly);
    check(count<Zapped>(all) == 1 && !game.fishers().at(1).hooked, "a jellyfish zaps, once");
    game.button(1, true);
    run(game, 0.6f);
    check(!game.fishers().at(1).hooked && game.fishers().at(1).depth < 1, "and the hook comes up empty");
    run(game, 1.5f);
    check(game.fishers().at(1).depth > 5, "afterwards everything works again");
}

void rounds() {
    std::cout << "Rounds\n";
    Game game = started(2);
    check(!game.leader(), "nobody leads without a fish");
    const Creature stripy = at(game, Kind::Stripy, 5, 25);
    game.button(1, true);
    run(game, 0.8f, stripy);
    game.button(1, false);
    run(game, 1.5f, stripy);
    check(game.leader() == 1, "the heaviest catch leads");
    run(game, game.time_left() - 2.0f);
    game.button(1, true);
    run(game, 1.9f);
    game.button(1, false);
    game.empty_sea();
    // Hooked in the last moment
    for (int i = 0; i < 30 && game.phase() == Phase::Playing; ++i) {
        game.empty_sea();
        if (!game.fishers().at(1).hooked) game.put(at(game, Kind::Angler, game.fishers().at(1).depth, 110));
        game.update(kDt);
    }
    check(game.phase() == Phase::Winner && game.fishers().at(1).weight == 135, "what's on the hook when the time is up still counts");
    check(game.winner() == 1, "and there's a winner");
    run(game, rules::kWinnerSeconds + 0.1f);
    check(game.phase() == Phase::Over, "then the round is over");

    Game lazy = started(3);
    run(lazy, rules::kSeconds + 1);
    check(lazy.phase() == Phase::Winner && !lazy.winner(), "nobody wins without a fish");

    Game golden(seats(2), 5);
    int came = 0;
    bool stayed = true;
    while (golden.phase() != Phase::Winner) {
        golden.update(kDt);
        came += count<GoldenAppeared>(golden.take_happenings());
        int here = 0;
        for (const Creature& c : golden.sea()) here += c.kind == Kind::Golden;
        stayed = stayed && here == came;
    }
    check(came == 1 && stayed, "one golden fish comes, and stays until the end");
}

void leaving() {
    std::cout << "Leaving\n";
    Game game = started(2);
    const Creature tuna = at(game, Kind::Tuna, 8, 70);
    game.button(1, true);
    run(game, 1.2f, tuna);
    game.button(1, false);
    run(game, 0.45f, tuna);
    check(game.fishers().at(1).hooked.has_value(), "a fish on the hook");
    game.remove_player(1);
    bool free = false;
    for (const Creature& c : game.sea()) free = free || c.weight == 70;
    check(free && game.fishers().size() == 1, "swims away when its fisher leaves");
    game.button(1, true);  // a late message from the phone
    game.remove_player(2);
    check(game.phase() == Phase::Over, "without players the round is over");
}

// How well different people do. `skill` 0: holds and lets go at random, like a small child.
// 1: goes for a fish, but lets go too early or too late. 2: nearly perfect.
struct Bot {
    int skill;
    float wait = 0.3f;
    bool down = false;
};

void people() {
    std::cout << "Different people\n";
    std::mt19937 rng(7);
    auto rnd = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng); };
    constexpr int kRounds = 60;
    std::array<double, 3> weight{}, fish{};
    std::array<int, 3> wins{}, golden{};
    int zaps = 0, boots = 0, empty_handed = 0;
    double golden_swam = 0;  // seconds until somebody had it
    for (int round = 0; round < kRounds; ++round) {
        Game game(seats(6), static_cast<unsigned>(round));
        std::map<net::PlayerId, Bot> bots;
        for (int i = 0; i < 6; ++i) bots[static_cast<net::PlayerId>(i + 1)] = {(i + round) % 3};
        while (game.phase() != Phase::Winner) {
            game.update(kDt);
            for (const Happening& happening : game.take_happenings()) {
                zaps += std::holds_alternative<Zapped>(happening);
                if (const auto* e = std::get_if<Hooked>(&happening); e && e->creature.kind == Kind::Golden) {
                    golden_swam += (rules::kGolden - game.time_left()) / kRounds;
                }
                if (const auto* e = std::get_if<Landed>(&happening)) {
                    boots += e->creature.kind == Kind::Boot;
                    golden[static_cast<std::size_t>(bots[e->id].skill)] += e->creature.kind == Kind::Golden;
                }
            }
            for (auto& [id, bot] : bots) {
                const Fisher& f = game.fishers().at(id);
                bot.wait -= kDt;
                if (bot.wait > 0) continue;
                if (bot.skill == 0 || f.hooked || f.zapped > 0) {
                    bot.down = bot.skill == 0 && !bot.down;
                    bot.wait = bot.skill ? 0.1f : rnd(0.2f, 1.8f);
                } else if (!bot.down) {
                    if (f.depth <= 0) bot.down = true;
                    bot.wait = 0.2f;
                } else {
                    // Would it hit something good if it let go now?
                    const float blur = bot.skill == 1 ? 3.0f : 0.5f;
                    bool good = false;
                    for (const Creature& c : game.sea()) {
                        const float rise = (f.depth - c.y) / rules::kRise;
                        if (rise < 0 || rise > 0.7f || c.weight < (bot.skill == 2 ? 20 : 5)) continue;
                        good = good || std::abs(c.x + c.speed * rise + rnd(-blur, blur) - f.x) < species(c.kind).half_w;
                    }
                    if (good) bot.down = false;
                    bot.wait = 0.12f;
                }
                game.button(id, bot.down);
            }
        }
        for (const auto& [id, bot] : bots) {
            const Fisher& f = game.fishers().at(id);
            const auto s = static_cast<std::size_t>(bot.skill);
            weight[s] += f.weight / 10.0 / (kRounds * 2);
            fish[s] += static_cast<double>(f.caught) / (kRounds * 2);
            wins[s] += game.winner() == id;
            empty_handed += f.caught == 0;
        }
    }
    const char* names[] = {"at random", "beginner", "good"};
    for (std::size_t s = 0; s < 3; ++s) {
        std::cout << "        " << names[s] << ": " << weight[s] << " kg, " << fish[s] << " fish, " << wins[s] << " of " << kRounds
                  << " wins, " << golden[s] << " golden fish\n";
    }
    std::cout << "        zaps per round " << zaps / double(kRounds) << ", boots " << boots / double(kRounds) << ", the golden fish swims for " << golden_swam << " s\n";
    check(empty_handed == 0, "everybody catches something, even at random");
    check(weight[1] > weight[0] * 0.9 && weight[2] > weight[1], "being good at it helps");
    check(weight[0] > weight[2] * 0.4, "but small children aren't left behind");
}

}  // namespace

int main() {
    hooks();
    rounds();
    leaving();
    people();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
