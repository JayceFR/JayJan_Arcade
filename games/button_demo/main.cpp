// Button demo: proves phone -> network thread -> queue -> game thread -> screen.
//
// Until the server works, press SPACE to act as a local test player (id 0).
// (SPACE does nothing until you finish Exercise 1, the queue!)

#include <map>
#include <string>
#include <variant>

#include <raylib.h>

#include "net/events.hpp"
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

    std::map<net::PlayerId, Player> players;
    events.push(net::PlayerJoined{kKeyboardPlayer});

    while (!WindowShouldClose()) {
        // --- Input: keyboard test player goes through the same queue -------
        if (IsKeyPressed(KEY_SPACE))  events.push(net::ButtonDown{kKeyboardPlayer});
        if (IsKeyReleased(KEY_SPACE)) events.push(net::ButtonUp{kKeyboardPlayer});

        // --- Drain all events that arrived since last frame -----------------
        while (auto event = events.try_pop()) {
            std::visit(Overloaded{
                [&](const net::PlayerJoined& e) { players[e.id] = Player{}; },
                [&](const net::PlayerLeft& e)   { players.erase(e.id); },
                [&](const net::ButtonDown& e) {
                    if (auto it = players.find(e.id); it != players.end()) {
                        it->second.held = true;
                        ++it->second.presses;
                    }
                },
                [&](const net::ButtonUp& e) {
                    if (auto it = players.find(e.id); it != players.end())
                        it->second.held = false;
                },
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
