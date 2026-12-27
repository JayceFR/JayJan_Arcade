// LIGHT FINGERS: thieves in a museum at night. The richest one wins when the time is up.
//
// One stick: pull it a little to tiptoe, all the way to run. Running is heard, and guards see
// whoever is in their light. Running into a thief makes them drop something. Loot only counts once it's in the hideout.
//
// Keyboard test player: hold the left mouse button to run to the mouse, the right one to tiptoe.
//
// This file is the glue: phones -> Game -> View, and Game -> phones and sounds.

#include "light_fingers.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "audio/audio.hpp"
#include "game.hpp"
#include "net/layout.hpp"
#include "overloaded.hpp"
#include "view.hpp"

namespace light_fingers {
namespace {

class LightFingersGame : public MiniGame {
public:
    LightFingersGame(net::Server& server, Screen& screen, const std::vector<Seat>& seats)
        : server_(server), game_(seats), view_(screen, game_) {}

    void handle(const net::Event& event) override {
        std::visit(Overloaded{
            [&](const net::StickInput& e) {
                if (e.control == "sneak") game_.stick(e.id, e.x, e.y);
            },
            [&](const net::PlayerLeft& e) { game_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        read_keyboard();
        const float before = game_.phase_time(), left_before = game_.time_left();
        game_.update(dt);
        // 3, 2, 1: the 3 comes with the start of the countdown
        if (game_.phase() == Phase::Countdown && std::floor(before) != std::floor(game_.phase_time())) {
            audio::play(audio::Sound::Tick);
        }
        if (game_.phase() == Phase::Playing) update_music(left_before);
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
    void read_keyboard() {
        if (!game_.thieves().contains(kKeyboard)) return;
        const bool run = IsMouseButtonDown(MOUSE_BUTTON_LEFT), tiptoe = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        const Vec way = view_.mouse_on_map() - game_.thieves().at(kKeyboard).at;
        const float distance = length(way);
        const float pull = distance < 0.2f ? 0 : run ? 1 : tiptoe ? 0.5f : 0;
        game_.stick(kKeyboard, pull == 0 ? 0 : way.x / distance * pull, pull == 0 ? 0 : way.y / distance * pull);
    }

    // Faster while a guard is after somebody, and the last ten seconds tick
    void update_music(float left_before) {
        const float left = game_.time_left();
        const bool chase = std::any_of(game_.guards().begin(), game_.guards().end(), [](const Guard& guard) { return guard.mood == Mood::Chase; });
        audio::set_speed(chase ? 1.3f : game_.alarm() ? 1.2f : 1);
        if (left < 10 && std::ceil(left_before) != std::ceil(left)) audio::play(audio::Sound::Tick);
    }

    void phase_changed(Phase phase) {
        for (const auto& [id, thief] : game_.thieves()) {
            switch (phase) {
                case Phase::Countdown:
                    server_.set_layout(id, net::Layout{}.set_title("LIGHT FINGERS").joystick("sneak", "SNEAK"));
                    server_.send_status(id, "Pull a little: tiptoe. All the way: run!");
                    break;
                // The same stick stays. Sending it again would let go for anyone holding it.
                case Phase::Playing: server_.send_status(id, "Steal, and bring it to the hideout!"); break;
                case Phase::Winner:
                    server_.set_layout(id, net::Layout{}.label((game_.winner() == id ? "\\o/\n\nYOU WIN!" : "Time's up!") +
                                                               std::string("\n\n$") + std::to_string(thief.banked)));
                    server_.send_status(id, "");
                    break;
                case Phase::Over: break;
            }
        }
    }

    void tell_phones(const Happening& happening) {
        std::visit(Overloaded{
            [&](const PhaseChanged& e) { phase_changed(e.phase); },
            [&](const PickedUp& e) {
                server_.vibrate(e.id, 40);
                if (e.value >= rules::kDiamond) {
                    server_.vibrate(e.id, 400);
                    server_.send_status(e.id, "THE DIAMOND! Guards see it from far away!");
                } else if (const auto it = game_.thieves().find(e.id); it != game_.thieves().end()) {
                    server_.send_status(e.id, "Carrying $" + std::to_string(it->second.carried()) + ". More, or to the hideout?");
                }
            },
            [&](const Banked& e) {
                server_.vibrate(e.id, 120);
                server_.send_status(e.id, "$" + std::to_string(e.value) + " is safe! Get more!");
            },
            [&](const Noticed& e) { server_.vibrate(e.id, 60); },
            [&](const Spotted& e) {
                server_.vibrate(e.id, 300);
                server_.send_status(e.id, "THEY SAW YOU! RUN!");
            },
            [&](const Caught& e) {
                server_.vibrate(e.id, 700);
                server_.send_status(e.id, e.value > 0 ? "CAUGHT! You lost $" + std::to_string(e.value) : "CAUGHT!");
            },
            [&](const Bumped& e) {
                server_.vibrate(e.id, 200);
                if (e.value > 0) {
                    server_.send_status(e.id, "Bumped! $" + std::to_string(e.value) + " fell out!");
                    server_.send_status(e.by, "Got them! Grab the $" + std::to_string(e.value) + "!");
                }
            },
            [&](const DiamondAppeared&) {
                for (const auto& [id, thief] : game_.thieves()) server_.send_status(id, "THE DIAMOND is out! $" + std::to_string(rules::kDiamond));
            },
            [&](const AlarmStarted&) {
                for (const auto& [id, thief] : game_.thieves()) {
                    server_.vibrate(id, 500);
                    server_.send_status(id, "ALARM! 20 seconds, get home!");
                }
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
                    audio::play(Song::LightFingers);
                    audio::play(Sound::Go);
                }
                if (e.phase == Phase::Winner) audio::play(game_.winner() ? Song::Winner : Song::None);
            },
            [](const PickedUp& e) { audio::play(e.value >= rules::kDiamond ? Sound::Sparkle : Sound::Coin); },
            [](const Banked&) { audio::play(Sound::CashIn); },
            [](const Heard&) { audio::play(Sound::Huh); },
            [](const Spotted&) { audio::play(Sound::Hey); },
            [](const Caught&) { audio::play(Sound::Caught); },
            [](const Bumped&) { audio::play(Sound::Bump); },
            [](const AlarmStarted&) { audio::play(Sound::Siren); },
            [](const DiamondAppeared&) { audio::play(Sound::Sparkle); },
            [](const auto&) {},
        }, happening);
    }

    net::Server& server_;
    Game game_;
    View view_;
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "LIGHT FINGERS",
        "Steal the most, stay out of the light!",
        "Pull a little to tiptoe, all the way to run. Bring the loot to the hideout!",
        5,
        {
            R"(###############################################)",
            R"(#                     #                       #)",
            R"(#    _[*]_          . # .    [$]              #)",
            R"(#    (o_o)      . : . # : . [=][=]            #)",
            R"(#    /{#}\=O . : . : .   : . :       ___      #)",
            R"(#     / \       . : . # : .         (-_-) $$  #)",
            R"(#                   . # .           /)#(\$$$$ #)",
            R"(#           $         #              / \  $$  #)",
            R"(##########     ########                       #)",
            R"(#                              $       ########)",
            R"(#      ___                                    #)",
            R"(#     (o.o)                 $         [$]     #)",
            R"(###############################################)",
        },
        {
            R"(44444444444444444444444444444444444444444444444)",
            R"(4                     4                       4)",
            R"(4    66666          5 4 5    353              4)",
            R"(4    66666      5 5 5 4 5 5 333333            4)",
            R"(4    6666666 5 5 5 5 5   5 5 5       111      4)",
            R"(4     6 6       5 5 5 4 5 5         11111 55  4)",
            R"(4                   5 4 5           111115555 4)",
            R"(4           5         4              1 1  55  4)",
            R"(4444444444     44444444                       4)",
            R"(4                              5       44444444)",
            R"(4      000                                    4)",
            R"(4     00000                 5         353     4)",
            R"(44444444444444444444444444444444444444444444444)",
        },
        [](net::Server& server, Screen& screen, const std::vector<Seat>& seats) -> std::unique_ptr<MiniGame> {
            return std::make_unique<LightFingersGame>(server, screen, seats);
        },
    };
    return info;
}

}  // namespace light_fingers
