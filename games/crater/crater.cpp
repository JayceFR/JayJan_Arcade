// Crater: tanks on destructible ground made of giant ASCII symbols.
//
// Last tank standing wins. Left stick drives: hold right (or left) to keep going
// round. Right stick aims: pull it ALL the way and let go to fire. Shoot at the
// ground to jump, and fire in the air to fly.
//
// Keyboard test player: A/D drive. Hold the left mouse button to aim, with the mouse
// far away for a full pull, and let go to fire.
//
// This file is the glue: phones -> Battle -> View, and Battle -> phones.

#include "crater.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <variant>

#include <raylib.h>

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
                if (e.control == "move") battle_.drive(e.id, e.x);
                if (e.control == "aim") battle_.aim(e.id, e.x, e.y);
            },
            [&](const net::PlayerLeft& e) { battle_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        read_keyboard();
        battle_.update(dt);
        const std::vector<Happening> happenings = battle_.take_happenings();
        for (const Happening& happening : happenings) tell_phones(happening);
        view_.update(battle_, happenings, dt);
    }

    void draw() override { view_.draw(battle_); }
    bool over() const override { return battle_.phase() == Phase::Over; }
    std::optional<net::PlayerId> winner() const override { return battle_.winner(); }

private:
    void read_keyboard() {
        if (!battle_.players().contains(kKeyboard)) return;
        battle_.drive(kKeyboard, static_cast<float>(IsKeyDown(KEY_D)) - static_cast<float>(IsKeyDown(KEY_A)));
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            battle_.aim(kKeyboard, 0, 0);
            return;
        }
        const Tank& tank = battle_.players().at(kKeyboard).tank;
        const Vector2 mouse = view_.mouse_in_cells();
        const float dx = mouse.x - tank.x, dy = mouse.y - tank.y;
        const float length = std::max(25.0f, std::hypot(dx, dy));  // 25 cells away = full pull
        battle_.aim(kKeyboard, dx / length, dy / length);
    }

    void phase_changed(Phase phase) {
        for (const auto& [id, player] : battle_.players()) {
            switch (phase) {
                case Phase::Countdown:
                    server_.set_layout(id, net::Layout{}
                                               .set_title("CRATER")
                                               .joystick("move", "DRIVE")
                                               .joystick("aim", "FIRE"));
                    server_.send_status(id, "Pull FIRE to the edge, then let go!");
                    break;
                case Phase::Playing:
                    // Keeps the sticks from the countdown. Sending them again would let go
                    // for anyone already holding one.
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
            [&](const Armed& e) { server_.vibrate(e.id, 15); },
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

    net::Server& server_;
    Battle battle_;
    View view_;
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "CRATER",
        "Last tank standing wins. 3 hits and you're out.",
        "Pull FIRE all the way and let go. Fire in the air to fly!",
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
