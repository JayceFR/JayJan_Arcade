// Red Light / Green Light.
//
// Hold your phone's button to walk, let go to stop. Moving on red sends you
// back to the start. The first phone to join is the host and starts the game.
//
//   F11 fullscreen    ESC quit
//
// This file is the glue: phones -> Game -> View, and Game -> phones.

#include <algorithm>
#include <charconv>
#include <exception>
#include <iostream>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "characters.hpp"
#include "game.hpp"
#include "net/events.hpp"
#include "net/layout.hpp"
#include "net/server.hpp"
#include "net/thread_safe_queue.hpp"
#include "view.hpp"

namespace {

constexpr std::uint16_t kPort = 8080;
constexpr std::size_t kMaxNameLength = 8;

// Lets std::visit take one lambda per type.
template <class... Fs>
struct Overloaded : Fs... { using Fs::operator()...; };

// ---- reading the lobby form ------------------------------------------------------

// Phone text is UTF-8. Keep the letters our font can draw, drop the rest.
std::u32string clean_name(const std::string& utf8) {
    std::u32string name;
    int count = 0;
    int* letters = LoadCodepoints(utf8.c_str(), &count);
    for (int i = 0; i < count && name.size() < kMaxNameLength; ++i) {
        const int c = letters[i];
        if ((c >= 32 && c < 127) || (c >= 0xA1 && c < 0x180)) name += static_cast<char32_t>(c);
    }
    UnloadCodepoints(letters);
    return name;
}

std::string field(const net::FormInput& form, const std::string& id) {
    const auto it = form.values.find(id);
    return it == form.values.end() ? "" : it->second;
}

int number(const std::string& text) {
    int value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);  // stays 0 if not a number
    return value;
}

Look read_look(const net::FormInput& form) {
    return {clean_name(field(form, "name")), number(field(form, "character")),
            number(field(form, "hat")), number(field(form, "color"))};
}

// ---- what phones show ----------------------------------------------------------------

net::Layout lobby_layout(const Look& look, bool is_host) {
    std::vector<std::string> characters, hats, colors;
    for (const auto& d : kDesigns) characters.push_back(to_utf8(d.face));
    for (const auto& h : kHats) hats.emplace_back(h.name);
    for (const auto& c : kColors) colors.emplace_back(c.name);

    net::Layout layout;
    layout.set_title("LOBBY")
        .portrait()
        .text_field("name", "Name", to_utf8(look.name), static_cast<int>(kMaxNameLength))
        .choice("character", "Character", characters, look.design)
        .choice("color", "Colour", colors, look.color)
        .choice("hat", "Hat", hats, look.hat)
        .submit_button("look", "SAVE LOOK");
    if (is_host) layout.submit_button("start", "START", "#a0ff3c");
    return layout;
}

net::Layout walk_layout(const Look& look) {
    return net::Layout{}
        .set_title("RED LIGHT / GREEN LIGHT")
        .button("walk", "HOLD TO WALK", net::ButtonStyle::Hold, net::Size::Huge,
                std::string(kColors[static_cast<std::size_t>(look.color)].css));
}

// Shows one player the right screen for the current phase.
void send_screen(net::Server& server, const Game& game, net::PlayerId id) {
    const auto it = game.players().find(id);
    if (it == game.players().end()) return;
    const Look& look = it->second.look;
    const bool is_host = game.host() == id;

    switch (game.phase()) {
        case Phase::Lobby:
            server.set_layout(id, lobby_layout(look, is_host));
            server.send_status(id, is_host ? "You're the HOST" : "You're in! Waiting for the host");
            break;
        case Phase::Countdown:
        case Phase::Playing:
            server.set_layout(id, walk_layout(look));
            server.send_status(id, game.phase() == Phase::Countdown ? "Get ready..." : "");
            break;
        case Phase::Winner: {
            const bool won = game.winner() == id;
            server.set_layout(id, net::Layout{}.label(won ? "\\o/\n\nYOU WIN!" : "So close!\n\nNext round soon"));
            server.send_status(id, "");
            break;
        }
    }
}

// ---- the game loop ---------------------------------------------------------------------

void run() {
    net::ThreadSafeQueue<net::Event> events;
    net::Server server(kPort, ARCADE_WEB_ROOT, events);
    server.start();

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Red Light / Green Light");
    SetTargetFPS(60);

    {  // the View must be destroyed before CloseWindow()
        Game game;
        View view("http://" + net::local_ipv4() + ":" + std::to_string(kPort));
        std::vector<net::PlayerId> waiting;  // phones that joined while the game was full

        auto join = [&](net::PlayerId id) {
            if (game.add_player(id)) {
                send_screen(server, game, id);
            } else {
                waiting.push_back(id);
                server.set_layout(id, net::Layout{}.label("The game is full.\nYou'll join when someone leaves."));
            }
        };

        auto leave = [&](net::PlayerId id) {
            const auto old_host = game.host();
            game.remove_player(id);
            std::erase(waiting, id);
            if (!waiting.empty() && game.players().size() < rules::kMaxPlayers) {
                const net::PlayerId next = waiting.front();
                waiting.erase(waiting.begin());
                join(next);
            }
            // The new host needs a START button.
            if (game.host() && game.host() != old_host && game.phase() == Phase::Lobby) {
                send_screen(server, game, *game.host());
            }
        };

        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();

            // 1. Phones -> game
            while (auto event = events.try_pop()) {
                std::visit(Overloaded{
                    [&](const net::PlayerJoined& e) { join(e.id); },
                    [&](const net::PlayerLeft& e) { leave(e.id); },
                    [&](const net::ButtonInput& e) {
                        if (e.control == "walk") game.set_holding(e.id, e.down);
                    },
                    [&](const net::FormInput& e) {
                        if (game.phase() != Phase::Lobby || !game.players().contains(e.id)) return;
                        game.set_look(e.id, read_look(e));
                        if (e.control == "start") game.start(e.id);  // ignored unless it's the host
                        else server.send_status(e.id, "Saved! Look at the big screen");
                    },
                    [&](const net::StickInput&) {},  // no joystick in this game
                }, *event);
            }

            // 2. Advance the rules. The cap stops everyone teleporting after a long
            //    pause (e.g. while the window is being dragged).
            const float dt = std::min(GetFrameTime(), 0.05f);
            game.update(dt);

            // 3. Game -> phones
            const std::vector<Happening> happenings = game.take_happenings();
            for (const Happening& happening : happenings) {
                std::visit(Overloaded{
                    [&](const PhaseChanged& e) {
                        // Phones already got the walk button at the countdown. Sending it
                        // again would let go for anyone who is already holding it.
                        if (e.phase == Phase::Playing) return;
                        for (const auto& [id, player] : game.players()) send_screen(server, game, id);
                    },
                    [&](const LightChanged& e) {
                        if (e.light != Light::Green) return;
                        for (const auto& [id, player] : game.players()) server.send_status(id, "");
                    },
                    [&](const PlayerCaught& e) {
                        server.vibrate(e.id, 300);
                        server.send_status(e.id, "CAUGHT! Wait for green");
                    },
                    [&](const PlayerWon& e) { server.vibrate(e.id, 800); },
                }, happening);
            }

            // 4. Draw
            view.update(game, happenings, dt);
            view.draw(game);
        }
    }

    CloseWindow();
    server.stop();
}

}  // namespace

int main() {
    try {
        run();
    } catch (const std::exception& e) {
        // Most likely: another game is still running and using the port.
        std::cerr << "Could not run the game: " << e.what() << "\n";
        return 1;
    }
}
