// Red Light / Green Light.
//
// Hold your phone's button to walk, let go to stop. Moving on red sends you back to
// the start. Keyboard test player: hold SPACE.
//
// This file is the glue: phones -> Game -> View, and Game -> phones.

#include "red_light.hpp"

#include <string>
#include <variant>

#include <raylib.h>

#include "characters.hpp"
#include "game.hpp"
#include "net/layout.hpp"
#include "overloaded.hpp"
#include "view.hpp"

namespace red_light {
namespace {

class RedLightGame : public MiniGame {
public:
    RedLightGame(net::Server& server, Screen& screen, const std::vector<Seat>& seats)
        : server_(server), game_(seats), view_(screen) {}

    void handle(const net::Event& event) override {
        std::visit(Overloaded{
            [&](const net::ButtonInput& e) {
                if (e.control == "walk") game_.set_holding(e.id, e.down);
            },
            [&](const net::PlayerLeft& e) { game_.remove_player(e.id); },
            [](const auto&) {},  // nothing else matters here
        }, event);
    }

    void update(float dt) override {
        game_.set_holding(kKeyboard, IsKeyDown(KEY_SPACE));  // ignored if nobody plays on it
        game_.update(dt);
        const std::vector<Happening> happenings = game_.take_happenings();
        for (const Happening& happening : happenings) tell_phones(happening);
        view_.update(game_, happenings, dt);
    }

    void draw() override { view_.draw(game_); }
    bool over() const override { return game_.phase() == Phase::Over; }
    std::optional<net::PlayerId> winner() const override { return game_.winner(); }

private:
    void phase_changed(Phase phase) {
        for (const auto& [id, player] : game_.players()) {
            switch (phase) {
                case Phase::Countdown: {
                    const std::string color(kColors[static_cast<std::size_t>(player.look.color)].css);
                    server_.set_layout(id, net::Layout{}
                                               .set_title("RED LIGHT / GREEN LIGHT")
                                               .button("walk", "HOLD TO WALK", net::ButtonStyle::Hold,
                                                       net::Size::Huge, color));
                    server_.send_status(id, "Get ready...");
                    break;
                }
                case Phase::Playing:
                    // Phones keep the walk button from the countdown. Sending it again would
                    // let go for anyone who is already holding it.
                    break;
                case Phase::Winner:
                    server_.set_layout(id, net::Layout{}.label(game_.winner() == id ? "\\o/\n\nYOU WIN!"
                                                                                    : "So close!"));
                    server_.send_status(id, "");
                    break;
                case Phase::Over: break;
            }
        }
    }

    void tell_phones(const Happening& happening) {
        std::visit(Overloaded{
            [&](const PhaseChanged& e) { phase_changed(e.phase); },
            [&](const LightChanged& e) {
                if (e.light != Light::Green) return;
                for (const auto& [id, player] : game_.players()) server_.send_status(id, "");
            },
            [&](const PlayerCaught& e) {
                server_.vibrate(e.id, 300);
                server_.send_status(e.id, "CAUGHT! Wait for green");
            },
            [&](const PlayerWon& e) { server_.vibrate(e.id, 800); },
        }, happening);
    }

    net::Server& server_;
    Game game_;
    View view_;
};

}  // namespace

const GameInfo& info() {
    static const GameInfo info = {
        "RED LIGHT",
        "First one across the line wins. Don't move on red!",
        "Hold the button to walk, let go to stop.",
        0,
        {
            R"(    \   \ | /   /    )",
            R"(   .--'''''''''--.   )",
            R"( .'    .-----.    '. )",
            R"(<     ( (@@@) )     >)",
            R"( '.    '-----'    .' )",
            R"(   '--.........--'   )",
            R"(    /   / | \   \    )",
        },
        {},
        [](net::Server& server, Screen& screen, const std::vector<Seat>& seats) -> std::unique_ptr<MiniGame> {
            return std::make_unique<RedLightGame>(server, screen, seats);
        },
    };
    return info;
}

}  // namespace red_light
