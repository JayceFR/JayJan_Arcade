// Crater: tanks on destructible ground made of giant ASCII symbols.
//
// Left stick drives: hold right (or left) to keep going round. Right stick aims:
// pull it ALL the way and let go to fire. Shoot at the ground to jump.
// (Next steps: health, a winner, lava, lobby and countdown.)
//
// Keyboard test player: A/D drive. Hold the left mouse button to aim, with the
// mouse far away for a full pull, and let go to fire. G new map, R respawn
// everyone, F11 fullscreen, ESC quit.
//
// This file is the glue: phones -> Battle -> View, and Battle -> phones.

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "battle.hpp"
#include "net/events.hpp"
#include "net/layout.hpp"
#include "net/server.hpp"
#include "net/thread_safe_queue.hpp"
#include "view.hpp"

namespace {

constexpr std::uint16_t kPort = 8080;
constexpr net::PlayerId kKeyboard = 0;

// Lets std::visit take one lambda per type.
template <class... Fs>
struct Overloaded : Fs... { using Fs::operator()...; };

void read_keyboard(Battle& battle, const View& view) {
    battle.drive(kKeyboard, static_cast<float>(IsKeyDown(KEY_D)) - static_cast<float>(IsKeyDown(KEY_A)));
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        battle.aim(kKeyboard, 0, 0);
        return;
    }
    const Tank& tank = battle.tanks().at(kKeyboard);
    const Vector2 mouse = view.mouse_in_cells();
    const float dx = mouse.x - tank.x, dy = mouse.y - tank.y;
    const float length = std::max(25.0f, std::hypot(dx, dy));  // 25 cells away = full pull
    battle.aim(kKeyboard, dx / length, dy / length);
}

void run() {
    net::ThreadSafeQueue<net::Event> events;
    net::Server server(kPort, ARCADE_WEB_ROOT, events);
    server.start();
    server.set_layout(
        net::Layout{}.set_title("CRATER").landscape().joystick("move", "DRIVE").joystick("aim", "FIRE"));

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Crater");
    SetTargetFPS(60);

    {  // the View must be destroyed before CloseWindow()
        View view("http://" + net::local_ipv4() + ":" + std::to_string(kPort));
        Battle battle;
        battle.add_player(kKeyboard);

        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
            if (IsKeyPressed(KEY_G)) battle.new_map();
            if (IsKeyPressed(KEY_R)) battle.respawn_all();

            // 1. Phones -> battle
            while (auto event = events.try_pop()) {
                std::visit(Overloaded{
                    [&](const net::PlayerJoined& e) {
                        battle.add_player(e.id);
                        server.send_status(e.id, "You're P" + std::to_string(e.id) + ". Pull FIRE to the edge, let go!");
                    },
                    [&](const net::PlayerLeft& e) { battle.remove_player(e.id); },
                    [&](const net::StickInput& e) {
                        if (e.control == "move") battle.drive(e.id, e.x);
                        if (e.control == "aim") battle.aim(e.id, e.x, e.y);
                    },
                    [&](const net::ButtonInput&) {},
                    [&](const net::FormInput&) {},
                }, *event);
            }
            read_keyboard(battle, view);

            // 2. Advance. The cap keeps a slow frame from moving anything too far.
            const float dt = std::min(GetFrameTime(), 0.05f);
            battle.update(dt);

            // 3. Battle -> phones
            const std::vector<Happening> happenings = battle.take_happenings();
            for (const Happening& happening : happenings) {
                std::visit(Overloaded{
                    [&](const Armed& e) { server.vibrate(e.id, 15); },
                    [&](const TankHit& e) { server.vibrate(e.id, e.id == e.by ? 60 : 250); },
                    [&](const Fired&) {},
                    [&](const Exploded&) {},
                }, happening);
            }

            // 4. Draw
            view.update(battle, happenings, dt);
            view.draw(battle);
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
