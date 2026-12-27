// BAMBOOM: bomb tag with rolling pandas, seen from above. Last panda rolling wins.
//
// One stick: pull it and let go, and the panda rolls that way until
// it hits something, rebounds and slowly stops.
// Touching another panda passes the bomb on. Eating bamboo makes you faster for a moment. Whoever is out goes on as a ghost, which can
// turn the others off course a little.
//
// Keyboard test player: click where to roll.
//
// This file is the glue: phones -> Game -> View, and Game -> phones and sounds.

#include "bamboom.hpp"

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

namespace bamboom {
namespace {

class BamboomGame : public MiniGame {
public:
    BamboomGame(net::Server& server, Screen& screen, const std::vector<Seat>& seats)
        : server_(server), game_(seats), view_(screen) {}

    void handle(const net::Event& event) override {
        std::visit(Overloaded{
            [&](const net::StickInput& e) {
                if (e.control == "roll") game_.stick(e.id, e.x, e.y);
            },
            [&](const net::PlayerLeft& e) { game_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        read_keyboard();
        const float before = game_.phase_time(), fuse_before = game_.fuse();
        game_.update(dt);
        // 3, 2, 1: the 3 comes with the start of the countdown
        if (game_.phase() == Phase::Countdown && std::floor(before) != std::floor(game_.phase_time())) {
            audio::play(audio::Sound::Tick);
        }
        update_music(fuse_before);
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
        if (!game_.pandas().contains(kKeyboard)) return;
        const Vec way = view_.mouse_on_map() - game_.pandas().at(kKeyboard).at;
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) game_.stick(kKeyboard, way.x, way.y);
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) game_.stick(kKeyboard, 0, 0);
    }

    // The music gets faster while the fuse burns, and the end of it ticks: every second,
    // then twice a second.
    void update_music(float fuse_before) {
        if (game_.phase() != Phase::Playing || game_.bombs().empty()) return;
        const float left = game_.fuse();
        audio::set_speed(1 + 0.45f * (1 - left / game_.fuse_length()));
        const float beats = left < 3 ? 2 : 1;
        if (left < 6 && std::ceil(fuse_before * beats) != std::ceil(left * beats)) audio::play(audio::Sound::Tick);
    }

    void phase_changed(Phase phase) {
        for (const auto& [id, panda] : game_.pandas()) {
            switch (phase) {
                case Phase::Countdown:
                    server_.set_layout(id, net::Layout{}.set_title("BAMBOOM").joystick("roll", "ROLL"));
                    server_.send_status(id, "Pull and let go to roll!");
                    break;
                // The same stick stays. Sending it again would let go for anyone holding it.
                case Phase::Playing: server_.send_status(id, "Run! Eat bamboo to go faster!"); break;
                case Phase::Winner:
                    server_.set_layout(id, net::Layout{}.label(game_.winner() == id ? "\\o/\n\nYOU WIN!" : "Round over!"));
                    server_.send_status(id, "");
                    break;
                case Phase::Over: break;
            }
        }
    }

    void tell_phones(const Happening& happening) {
        std::visit(Overloaded{
            [&](const PhaseChanged& e) { phase_changed(e.phase); },
            [&](const BombGiven& e) { got_bomb(e.id); },
            [&](const BombPassed& e) {
                got_bomb(e.to);
                server_.send_status(e.from, "Phew! Now run!");
            },
            [&](const Blasted& e) {
                server_.vibrate(e.id, 800);
                server_.send_status(e.id, "BOOM! You're a ghost: roll into them");
            },
            [&](const Nudged& e) { server_.vibrate(e.ghost, 60); },
            [](const auto&) {},
        }, happening);
    }

    void got_bomb(net::PlayerId id) {
        server_.vibrate(id, 350);
        server_.send_status(id, "YOU HAVE THE BOMB! Touch someone!");
    }

    void make_sound(const Happening& happening) {
        using audio::Song;
        using audio::Sound;
        std::visit(Overloaded{
            [&](const PhaseChanged& e) {
                if (e.phase == Phase::Countdown) audio::play(Sound::Tick);
                if (e.phase == Phase::Playing) {
                    audio::play(Song::Bamboom);
                    audio::play(Sound::Go);
                }
                if (e.phase == Phase::Winner) audio::play(game_.winner() ? Song::Winner : Song::None);
            },
            [](const BombGiven&) { audio::play(Sound::BombGiven); },
            [](const BombPassed&) { audio::play(Sound::BombPassed); },
            [](const Blasted&) {
                audio::set_speed(1);
                audio::play(Sound::Explosion);
                audio::play(Sound::Died);
            },
            [](const Bumped&) { audio::play(Sound::Bump); },
            [](const Bounced& e) { audio::play(e.scrape ? Sound::Scrape : Sound::Thud); },
            [](const Boinged&) { audio::play(Sound::Boing); },
            [](const BambooEaten&) { audio::play(Sound::Crunch); },
            [](const BambooBlasted&) {},
            [](const BambooGrown&) {},
            [](const Nudged&) { audio::play(Sound::Boo); },
        }, happening);
    }

    net::Server& server_;
    Game game_;
    View view_;
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "BAMBOOM",
        "Don't hold the bomb when time's up!",
        "Pull the stick and let go to roll. Touch someone to pass the bomb!",
        2,
        {
            R"( H/ \H                 *                 H/ \H )",
            R"(\H   H/               +                 \H   H/)",
            R"( H   H\             (@@@)                H\  H )",
            R"(/H   H             (@@@@@)              /H   H )",
            R"( H\ /H              (@@@)                H  /H )",
            R"(         __     __            __     __        )",
            R"(        (##)---(##)          (##)---(##)       )",
            R"( ~ ~~  /  _     _  \        /  _     _  \  ~~~ )",
            R"(~~ ~  |  (#)   (#)  |      |  (#)   (#)  |  ~ ~)",
            R"( ~~ ~ |     (#)     |      |     (#)     | ~~~ )",
            R"(  ~~~  \    \_/    /        \     o     /  ~ ~ )",
            R"(        '--%%%%%--'          '--%%%%%--'       )",
            R"(.,'.'",.'.,',.'"'.,.',.'.,"',.'.,'.',."'.,.'.,')",
        },
        {
            R"( 22 22                 5                 22 22 )",
            R"(22   22               3                 22   22)",
            R"( 2   22             33333                22  2 )",
            R"(22   2             3333333              22   2 )",
            R"( 22 22              33333                2  22 )",
            R"(         77     77            77     77        )",
            R"(        74477777447          74477777447       )",
            R"( 1 11  7  7     7  7        7  7     7  7  000 )",
            R"(11 1  7  747   747  7      7  747   747  7  0 0)",
            R"( 11 1 7     747     7      7     747     7 000 )",
            R"(  111  7    777    7        7     7     7  0 0 )",
            R"(        777111117777         77700000777       )",
            R"(22222222222222222222222222222222222222222222222)",
        },
        [](net::Server& server, Screen& screen, const std::vector<Seat>& seats) -> std::unique_ptr<MiniGame> {
            return std::make_unique<BamboomGame>(server, screen, seats);
        },
    };
    return info;
}

}  // namespace bamboom
