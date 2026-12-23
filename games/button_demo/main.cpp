// Button demo: proves phone -> network thread -> queue -> game thread -> screen,
// and (once Exercise 6 is done) game -> phone: layout, status text, vibration.
//
// SPACE acts as a local test player (id 0).
// The first PHONE to join is the host (shown with a crown).

#include <map>
#include <string>
#include <variant>

#include <raylib.h>

#include "net/events.hpp"
#include "net/layout.hpp"
#include "net/server.hpp"
#include "net/thread_safe_queue.hpp"

namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr std::uint16_t kPort = 8080;
constexpr net::PlayerId kKeyboardPlayer = 0;

// Helper that lets std::visit take several lambdas, one per event type.
template <class... Fs>
struct Overloaded : Fs... { using Fs::operator()...; };

struct Player {
    bool held = false;
    int presses = 0;
};

const Color kPlayerColors[] = {RED, BLUE, GREEN, ORANGE, PURPLE, PINK, GOLD, SKYBLUE};

}  // namespace

int main() {
    net::ThreadSafeQueue<net::Event> events;
    net::Server server(kPort, ARCADE_WEB_ROOT, events);
    server.start();

    const std::string join_url =
        "http://" + net::local_ipv4() + ":" + std::to_string(kPort);

    InitWindow(kWidth, kHeight, "JayJan Arcade - Button Demo");
    SetTargetFPS(60);

    // Every phone shows one huge hold button with the id "press".
    server.set_layout(net::Layout{}
                          .set_title("BUTTON DEMO")
                          .button("press", "PRESS", net::ButtonStyle::Hold, net::Size::Huge));

    std::map<net::PlayerId, Player> players;
    events.push(net::PlayerJoined{kKeyboardPlayer});

    // The host is the phone that has been connected longest. Player ids only
    // ever go up, so that's the smallest phone id still in the game.
    auto host = [&]() -> net::PlayerId {
        for (const auto& [id, p] : players)
            if (id != kKeyboardPlayer) return id;
        return 0;  // no phones
    };

    while (!WindowShouldClose()) {
        // --- Input: keyboard test player goes through the same queue -------
        if (IsKeyPressed(KEY_SPACE)) events.push(net::ButtonInput{kKeyboardPlayer, "press", true});
        if (IsKeyReleased(KEY_SPACE)) events.push(net::ButtonInput{kKeyboardPlayer, "press", false});

        // --- Drain all events that arrived since last frame -----------------
        while (auto event = events.try_pop()) {
            std::visit(Overloaded{
                [&](const net::PlayerJoined& e) {
                    players[e.id] = Player{};
                    if (e.id != kKeyboardPlayer) {
                        server.send_status(e.id, e.id == host() ? "You're the HOST" : "You're in!");
                    }
                },
                [&](const net::PlayerLeft& e) {
                    const bool was_host = e.id == host();
                    players.erase(e.id);
                    if (was_host && host() != 0) server.send_status(host(), "You're the HOST now");
                },
                [&](const net::ButtonInput& e) {
                    auto it = players.find(e.id);
                    if (it == players.end() || e.control != "press") return;
                    it->second.held = e.down;
                    if (e.down) {
                        ++it->second.presses;
                        if (it->second.presses % 10 == 0) server.vibrate(e.id, 150);  // a little reward
                    }
                },
                [&](const net::StickInput&) {},  // not used in this demo
                [&](const net::FormInput&) {},   // not used in this demo
            }, *event);
        }

        // --- Draw ----------------------------------------------------------
        BeginDrawing();
        ClearBackground(RAYWHITE);

        DrawText("Join on your phone:", 40, 30, 30, DARKGRAY);
        DrawText(join_url.c_str(), 40, 70, 40, BLACK);

        int i = 0;
        const int slot = kWidth / 8;
        for (const auto& [id, p] : players) {
            const Color c = kPlayerColors[i % 8];
            const int x = slot / 2 + i * slot;
            const int y = kHeight / 2;
            DrawCircle(x, y, p.held ? 60.0f : 45.0f, p.held ? c : Fade(c, 0.4f));
            DrawText(TextFormat("P%u", id), x - 15, y + 80, 30, DARKGRAY);
            if (id != kKeyboardPlayer && id == host()) DrawText("HOST", x - 30, y - 100, 25, GOLD);
            DrawText(TextFormat("%d", p.presses), x - 15, y + 115, 25, GRAY);
            ++i;
        }

        DrawText("SPACE = test player 0   ESC = quit", 40, kHeight - 40, 20, GRAY);
        EndDrawing();
    }

    CloseWindow();
    server.stop();
    return 0;
}
