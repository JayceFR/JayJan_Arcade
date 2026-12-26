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
    bool always_warned = true, right_length = true;
    for (unsigned seed = 0; seed < 100; ++seed) {
        Game game({{1, {}}}, seed);
        Light light = Light::Green;
        float seconds = 0;
        for (int frame = 0; frame < 60 * 60; ++frame) {  // nobody walks, so it goes on for ever
            game.update(kDt);
            seconds += kDt;
            if (game.light() == light) continue;
            if (light == Light::Warning) {
                ++warnings;
                fakes += game.light() == Light::Green;
                right_length = right_length && seconds > rules::kWarningMin - 0.05f && seconds < rules::kWarningMax + 0.05f;
                if ((game.light() == Light::Green) != game.was_fake()) always_warned = false;
            }
            if (game.light() == Light::Red) {
                ++reds;
                always_warned = always_warned && light == Light::Warning;
            }
            light = game.light();
            seconds = 0;
        }
    }
    const float share = static_cast<float>(fakes) / static_cast<float>(warnings);
    std::cout << "        " << warnings << " warnings, " << share * 100 << "% fake, " << reds << " reds\n";
    check(always_warned, "red never comes without a warning");
    check(share > rules::kFakeChance - 0.05f && share < rules::kFakeChance + 0.05f, "the right share of warnings is fake");
    check(right_length, "warnings last as long as they should");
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
                caught_early += game.light() != Light::Red || game.light_time() < rules::kGrace;
            }
        }
    }
    check(caught > 0 && caught_early == 0, "walking is safe on green, during any warning and for a moment after red");
}

}  // namespace

int main() {
    lights();
    walking();
    std::cout << (all_ok ? "\nAll good.\n" : "\nSomething is broken: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
