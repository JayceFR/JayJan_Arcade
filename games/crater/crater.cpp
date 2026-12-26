// Crater: tanks on destructible ground made of giant ASCII symbols.
//
// Last tank standing wins. Two buttons drive: hold right (or left) to keep going
// round. The stick aims: let go to fire. Shoot at the ground to jump, and fire in the
// air to fly.
//
// Keyboard test player: A/D drive. Hold the left mouse button to aim, let go to fire.
//
// This file is the glue: phones -> Battle -> View, and Battle -> phones.

#include "crater.hpp"

#include <cmath>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "audio/audio.hpp"
#include "battle.hpp"
#include "net/layout.hpp"
#include "overloaded.hpp"
#include "view.hpp"

namespace crater {
namespace {

std::string hearts_text(const Player& player) {
    std::string text;
    for (int i = 0; i < rules::kHearts; ++i) text += i < player.hearts ? "♥ " : "♡ ";
    return text;
}

class CraterGame : public MiniGame {
public:
    CraterGame(net::Server& server, Screen& screen, const std::vector<Seat>& seats)
        : server_(server), battle_(seats), view_(screen) {}

    void handle(const net::Event& event) override {
        std::visit(Overloaded{
            [&](const net::StickInput& e) {
                if (e.control == "aim") battle_.aim(e.id, e.x, e.y);
            },
            [&](const net::ButtonInput& e) {
                if (e.control == "left") press(e.id, -1, e.down);
                if (e.control == "right") press(e.id, 1, e.down);
            },
            [&](const net::PlayerLeft& e) { battle_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        read_keyboard();
        const float before = battle_.phase_time();
        battle_.update(dt);
        // 3, 2, 1: the 3 comes with the start of the countdown
        if (battle_.phase() == Phase::Countdown && std::floor(before) != std::floor(battle_.phase_time())) {
            audio::play(audio::Sound::Tick);
        }
        const std::vector<Happening> happenings = battle_.take_happenings();
        for (const Happening& happening : happenings) {
            tell_phones(happening);
            make_sound(happening);
        }
        update_music();
        view_.update(battle_, happenings, dt);
    }

    void draw() override { view_.draw(battle_); }
    bool over() const override { return battle_.phase() == Phase::Over; }
    std::optional<net::PlayerId> winner() const override { return battle_.winner(); }

private:
    // While both buttons are down (a thumb rolling from one to the other), the newest one
    // counts. Letting go of it goes back to the other.
    void press(net::PlayerId id, int way, bool down) {
        std::vector<int>& held = held_[id];
        std::erase(held, way);
        if (down) held.push_back(way);
        battle_.drive(id, held.empty() ? 0 : held.back());
    }

    void read_keyboard() {
        if (!battle_.players().contains(kKeyboard)) return;
        battle_.drive(kKeyboard, IsKeyDown(KEY_D) - IsKeyDown(KEY_A));
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            battle_.aim(kKeyboard, 0, 0);
            return;
        }
        const Tank& tank = battle_.players().at(kKeyboard).tank;
        const Vector2 mouse = view_.mouse_in_cells();
        const float dx = mouse.x - tank.x, dy = mouse.y - tank.y;
        battle_.aim(kKeyboard, dx, dy);  // only the direction matters
    }

    void phase_changed(Phase phase) {
        for (const auto& [id, player] : battle_.players()) {
            switch (phase) {
                case Phase::Countdown:
                    server_.set_layout(id, net::Layout{}
                                               .set_title("CRATER")
                                               .button("left", "<", net::ButtonStyle::Hold)
                                               .button("right", ">", net::ButtonStyle::Hold)
                                               .joystick("aim", "FIRE"));
                    server_.send_status(id, "Drag FIRE to aim, let go to shoot!");
                    break;
                case Phase::Playing:
                    // Keeps the controls from the countdown. Sending them again would let
                    // go for anyone already holding one.
                    server_.send_status(id, hearts_text(player));
                    break;
                case Phase::Winner:
                    server_.set_layout(id, net::Layout{}.label(battle_.winner() == id ? "\\o/\n\nYOU WIN!"
                                                                                      : "Round over!"));
                    server_.send_status(id, "");
                    break;
                case Phase::Over: break;
            }
        }
    }

    void tell_phones(const Happening& happening) {
        std::visit(Overloaded{
            [&](const PhaseChanged& e) { phase_changed(e.phase); },
            [&](const HeartLost& e) {
                server_.vibrate(e.id, 250);
                const auto it = battle_.players().find(e.id);
                if (it != battle_.players().end()) server_.send_status(e.id, hearts_text(it->second));
            },
            [&](const Died& e) {
                server_.vibrate(e.id, 700);
                server_.set_layout(e.id, net::Layout{}.label("You're out!\n\nWatch the big screen"));
                server_.send_status(e.id, "");
            },
            [&](const Fired&) {},
            [&](const Exploded&) {},
        }, happening);
    }

    void make_sound(const Happening& happening) {
        using audio::Song;
        using audio::Sound;
        std::visit(Overloaded{
            [&](const PhaseChanged& e) {
                if (e.phase == Phase::Countdown) audio::play(Sound::Tick);
                if (e.phase == Phase::Playing) {
                    audio::play(Song::Crater);
                    audio::play(Sound::Go);
                }
                if (e.phase == Phase::Winner) audio::play(battle_.winner() ? Song::Winner : Song::None);
            },
            [](const Fired&) { audio::play(Sound::Fire); },
            [](const Exploded&) { audio::play(Sound::Explosion); },
            [](const HeartLost&) { audio::play(Sound::Hurt); },
            [](const Died&) { audio::play(Sound::Died); },
        }, happening);
    }

    // Faster while the lava rises
    void update_music() {
        if (battle_.phase() != Phase::Playing) return;
        const bool rising = battle_.lava() < rules::kLavaStart;
        if (rising && !lava_rising_) audio::play(audio::Sound::LavaAlarm);
        lava_rising_ = rising;
        const float risen = (rules::kLavaStart - battle_.lava()) / (rules::kLavaStart - rules::kLavaTop);
        audio::set_speed(1 + 0.4f * risen);
    }

    net::Server& server_;
    Battle battle_;
    View view_;
    bool lava_rising_ = false;
    std::map<net::PlayerId, std::vector<int>> held_;  // drive buttons that are down, newest last
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "CRATER",
        "Last tank standing wins. 3 hits and you're out.",
        "Drag FIRE to aim, let go to shoot. Fire in the air to fly!",
        3,
        {
            R"(     . - =>         *    #    %   *         <= - .     )",
            R"(    /\_/\     _I_       \  |  /       ,^,      \ /     )",
            R"(    (o.o)=   [o_o]=   --  @@@  --   =[-=-]   =(O_O)    )",
            R"(    (o0O)    (o0O)      /  |  \      (o0O)    (o0O)    )",
            R"( ###################.             .################### )",
            R"(  ####################.         .####################  )",
            R"(     ####################.   .####################     )",
            R"(          ###################################          )",
            R"(              '    '       '      '      '             )",
            R"(                                                       )",
            R"(^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~^~~^~)",
            R"(#%&@%#~=#%&@%#~=#%&@%#~=#%&@%#~=#%&@%#~=#%&@%#~=#%&@%#~)",
        },
        {
            R"(     7 7 77         3    3    3   3         77 7 7     )",
            R"(    00000     111       5  5  5       222      4 4     )",
            R"(    777770   777771   55  777  55   277777   477777    )",
            R"(    00000    11111      5  5  5      22222    44444    )",
            R"( 33333333333333333333             33333333333333333333 )",
            R"(  555555555555555555553         355555555555555555555  )",
            R"(     555555555555555555553   355555555555555555555     )",
            R"(          55555555555555555555555555555555555          )",
            R"(              3    3       3      3      3             )",
            R"(                                                       )",
            R"(5555555555555555555555555555555555555555555555555555555)",
            R"(3333333333333333333333333333333333333333333333333333333)",
        },
        [](net::Server& server, Screen& screen, const std::vector<Seat>& seats) -> std::unique_ptr<MiniGame> {
            return std::make_unique<CraterGame>(server, screen, seats);
        },
    };
    return info;
}

}  // namespace crater
