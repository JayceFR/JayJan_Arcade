// HOOK & HOPE: one-button fishing. The heaviest catch wins.
//
// Hold the button: the hook sinks. Let go: it comes up, and takes the first thing it touches.
// The big ones live deep down, between jellyfish and old boots. In the last 15 seconds a
// golden fish comes.
//
// Keyboard test player: SPACE.
//
// This file is the glue: phones -> Game -> View, and Game -> phones and sounds.

#include "hook_hope.hpp"

#include <cmath>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "audio/audio.hpp"
#include "characters.hpp"
#include "game.hpp"
#include "net/layout.hpp"
#include "overloaded.hpp"
#include "view.hpp"

namespace hook_hope {
namespace {

class HookHopeGame : public MiniGame {
public:
    HookHopeGame(net::Server& server, Screen& screen, const std::vector<Seat>& seats)
        : server_(server), game_(seats), view_(screen) {}

    void handle(const net::Event& event) override {
        std::visit(Overloaded{
            [&](const net::ButtonInput& e) {
                if (e.control == "hook") game_.button(e.id, e.down);
            },
            [&](const net::PlayerLeft& e) { game_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        if (IsKeyPressed(KEY_SPACE)) game_.button(kKeyboard, true);
        if (IsKeyReleased(KEY_SPACE)) game_.button(kKeyboard, false);

        const float before = game_.phase_time(), left_before = game_.time_left();
        game_.update(dt);
        // 3, 2, 1 (the 3 comes with the start of the countdown), and the last five seconds
        const bool new_second = std::floor(before) != std::floor(game_.phase_time());
        if (game_.phase() == Phase::Countdown && new_second) audio::play(audio::Sound::Tick);
        if (game_.phase() == Phase::Playing && left_before < 5 && new_second) audio::play(audio::Sound::Tick);

        const std::vector<Happening> happenings = game_.take_happenings();
        for (const Happening& happening : happenings) {
            tell_phones(happening);
            make_sound(happening);
        }
        view_.update(game_, happenings, dt);
    }

    void draw() override { view_.draw(game_); }
    bool over() const override { return game_.phase() == Phase::Over; }
    std::optional<net::PlayerId> winner() const override { return game_.winner(); }

private:
    void phase_changed(Phase phase) {
        for (const auto& [id, fisher] : game_.fishers()) {
            switch (phase) {
                case Phase::Countdown:
                    server_.set_layout(id, net::Layout{}.set_title("HOOK & HOPE").button(
                        "hook", "HOLD", net::ButtonStyle::Hold, net::Size::Huge,
                        std::string(kColors[static_cast<std::size_t>(fisher.look.color)].css)));
                    server_.send_status(id, "Hold = down, let go = up!");
                    break;
                case Phase::Playing: break;  // the same button stays, somebody may be holding it
                case Phase::Winner:
                    server_.set_layout(id, net::Layout{}.label(
                        (game_.winner() == id ? "\\o/\n\nYOU WIN!\n\n" : "Time's up!\n\n") + kilos(fisher.weight)));
                    server_.send_status(id, "");
                    break;
                case Phase::Over: break;
            }
        }
    }

    void tell_phones(const Happening& happening) {
        std::visit(Overloaded{
            [&](const PhaseChanged& e) { phase_changed(e.phase); },
            [&](const Hooked& e) {
                server_.vibrate(e.id, e.creature.kind == Kind::Golden ? 500 : 60 + e.creature.weight);
                server_.send_status(e.id, "Something's on the hook!");
            },
            [&](const Landed& e) {
                if (game_.phase() == Phase::Winner) return;  // the phone shows the result already
                const int total = game_.fishers().at(e.id).weight;
                server_.send_status(e.id, e.creature.kind == Kind::Boot
                    ? "An old boot ..."
                    : std::string(species(e.creature.kind).name) + ", " + kilos(e.creature.weight) + "! You have " + kilos(total));
            },
            [&](const Zapped& e) {
                server_.vibrate(e.id, 400);
                server_.send_status(e.id, "ZAP! Look out for jellyfish");
            },
            [](const auto&) {},
        }, happening);
    }

    void make_sound(const Happening& happening) {
        using audio::Song;
        using audio::Sound;
        std::visit(Overloaded{
            [&](const PhaseChanged& e) {
                if (e.phase == Phase::Countdown) audio::play(Sound::Tick);
                if (e.phase == Phase::Playing) {
                    audio::play(Song::HookHope);
                    audio::play(Sound::Go);
                }
                if (e.phase == Phase::Winner) {
                    audio::set_speed(1);
                    audio::play(game_.winner() ? Song::Winner : Song::None);
                }
            },
            [](const Dropped&) { audio::play(Sound::Plop); },
            [](const Hooked&) { audio::play(Sound::Bite); },
            [](const Landed& e) {
                audio::play(e.creature.kind == Kind::Boot ? Sound::OldBoot : e.creature.weight >= 70 ? Sound::BigCatch : Sound::Catch);
            },
            [](const Zapped&) { audio::play(Sound::Zap); },
            [](const GoldenAppeared&) {
                audio::play(Sound::Sparkle);
                audio::set_speed(1.25f);
            },
        }, happening);
    }

    net::Server& server_;
    Game game_;
    View view_;
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "HOOK & HOPE",
        "Catch the heaviest fish!",
        "Hold to let the hook sink, let go to pull it up. Mind the jellyfish!",
        1,
        {
            R"(          ___                    \^^^/         )",
            R"(         (o_o)----.              (o.o)----.    )",
            R"(         /[#]\    |              /(~)\    |    )",
            R"(      \___________/           \___________/    )",
            R"(~~~~~~~\=========/|~~~~~~~~~~~~\=========/~~|~~)",
            R"(                  |                         |  )",
            R"(  \\  .-""-.      |      _.---._            |  )",
            R"(   >#{::;:(o>     |     /:.:::.:\           J  )",
            R"(  //  `-..-'      J     |:.o:_:o|              )",
            R"(                         '~"~"~"~'     /|      )",
            R"( )    o     __/\/\/\_     ) ( ) (   _.'#|-._  /)",
            R"((    .   }$$*$*$*$*(@)>   ( ) (  >##:::::((O\ ))",
            R"(.).:._(_..:`\/\/\/\/'.:.__.:.)_.:.`'-.\\--''.(.)",
        },
        {
            R"(          000                    55555         )",
            R"(         0000033333              6666633333    )",
            R"(         00000    7              66666    7    )",
            R"(      3333333333333           3333333333333    )",
            R"(11111113333333333371111111111113333333333311711)",
            R"(                  7                         7  )",
            R"(  11  111111      7      4444444            7  )",
            R"(   11111111171    7     444444444           7  )",
            R"(  11  111111      7     444744474              )",
            R"(                         444444444     66      )",
            R"( 2    1     55555555555   4 4 4 4   666666666 2)",
            R"(2    1   55555555557775   4 4 4  666666666676 2)",
            R"(22333323333355555555553333333332333666666633323)",
        },
        [](net::Server& server, Screen& screen, const std::vector<Seat>& seats) -> std::unique_ptr<MiniGame> {
            return std::make_unique<HookHopeGame>(server, screen, seats);
        },
    };
    return info;
}

}  // namespace hook_hope
