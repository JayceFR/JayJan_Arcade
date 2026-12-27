// Checks for the rules of Red Light / Green Light. No window, no phones. Run:
//   ./build/debug/games/red_light/red_light_tests

#include <algorithm>
#include <iostream>
#include <string>

#include "game.hpp"

using namespace red_light;

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

constexpr float kDt = 1.0f / 60;

void lights() {
    std::cout << "Lights\n";
    int warnings = 0, fakes = 0, reds = 0;
    int waits = 0, again = 0, in_a_row = 0, most = 0;
    bool always_warned = true, right_length = true;
    for (unsigned seed = 0; seed < 100; ++seed) {
        Game game({{1, {}}}, seed);
        Light light = Light::Green;
        float seconds = 0;
        for (int frame = 0; frame < 60 * 60; ++frame) {  // nobody walks, so it goes on for ever
            game.update(kDt);
            seconds += kDt;
            if (game.light() == light) continue;
            if (light == Light::Warning || light == Light::Wait) {
                right_length = right_length && seconds > rules::kWarningMin - 0.05f && seconds < rules::kWarningMax + 0.05f;
            }
            if (light == Light::Warning) {
                ++warnings;
                fakes += game.light() == Light::Green;
            }
            if (light == Light::Wait) {
                ++waits;
                again += game.light() == Light::Red;
            }
            always_warned = always_warned && (game.light() == Light::Green && light == Light::Warning) == game.was_fake();
            // After green always a warning, after red always a wait
            if (light == Light::Green) always_warned = always_warned && game.light() == Light::Warning;
            always_warned = always_warned && (game.light() == Light::Wait) == (light == Light::Red);
            reds += game.light() == Light::Red;
            in_a_row = game.light() == Light::Green ? 0 : in_a_row + (game.light() == Light::Red);
            most = std::max(most, in_a_row);
            light = game.light();
            seconds = 0;
        }
    }
    const float share = static_cast<float>(fakes) / static_cast<float>(warnings);
    std::cout << "        " << warnings << " warnings, " << share * 100 << "% fake, " << reds << " reds\n";
    const float again_share = static_cast<float>(again) / static_cast<float>(waits);
    std::cout << "        " << waits << " waits after a red, " << again_share * 100 << "% red again, up to " << most << " reds in a row\n";
    check(always_warned, "after green always comes a warning, after red always a wait");
    check(share > rules::kFakeChance - 0.05f && share < rules::kFakeChance + 0.05f, "the right share of warnings is fake");
    check(again_share > rules::kRedAgain - 0.05f && again_share < rules::kRedAgain + 0.05f && most >= 3, "red can come again and again");
    check(right_length, "warnings and waits last as long as they should");
}

void walking() {
    std::cout << "\nWalking\n";
    int caught_early = 0, caught = 0;
    for (unsigned seed = 0; seed < 50; ++seed) {
        Game game({{1, {}}}, seed);
        game.set_holding(1, true);  // never lets go
        while (game.phase() != Phase::Winner && game.phase_time() < 60) {
            game.update(kDt);
            for (const Happening& happening : game.take_happenings()) {
                if (!std::holds_alternative<PlayerCaught>(happening)) continue;
                ++caught;
                const bool stop = game.light() == Light::Red || game.light() == Light::Wait;
                caught_early += !stop || (game.reds() == 1 && game.light() == Light::Red && game.light_time() < rules::kGrace);
            }
        }
    }
    check(caught > 0 && caught_early == 0, "walking is safe on green, during any warning and for a moment after the first red");
}

// Somebody who stands still on red, but starts walking when "wait for it" shows.
void impatience() {
    int waits = 0, caught = 0;
    for (unsigned seed = 0; seed < 50; ++seed) {
        Game game({{1, {}}}, seed);
        while (game.phase() != Phase::Winner && game.phase_time() < 60) {
            game.set_holding(1, game.light() == Light::Wait);
            game.update(kDt);
            for (const Happening& happening : game.take_happenings()) {
                if (const auto* change = std::get_if<LightChanged>(&happening)) waits += change->light == Light::Wait;
                caught += std::holds_alternative<PlayerCaught>(happening);
            }
        }
    }
    std::cout << "        " << waits << " waits, caught " << caught << " times\n";
    check(caught > 100, "walking while waiting gets you caught");
}

}  // namespace

int main() {
    lights();
    walking();
    impatience();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
