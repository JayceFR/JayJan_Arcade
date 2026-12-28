// JayJan Arcade: one lobby for all the games.
//
// Everyone joins once and stays connected. The host (the first phone) presses START,
// everyone votes for a game, the winning game plays one round, and then it's back to
// the lobby with one more win for somebody.
//
// Laptop keys: F11 fullscreen, M sound on/off, BACKSPACE stops the round, SPACE skips the
// logo, ESC quit.
// Keyboard test player: K joins, ENTER starts when there are no phones, 1 to 5 vote.
// (How to play each game with the keyboard: see the .cpp named after the game.)
//
// This file is the glue: phones -> Party and the running game, Party -> phones.

#include <algorithm>
#include <charconv>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <raylib.h>

#include "audio/audio.hpp"
#include "bamboom/bamboom.hpp"
#include "characters.hpp"
#include "crater/crater.hpp"
#include "hook_hope/hook_hope.hpp"
#include "light_fingers/light_fingers.hpp"
#include "lobby.hpp"
#include "net/events.hpp"
#include "net/layout.hpp"
#include "net/server.hpp"
#include "net/thread_safe_queue.hpp"
#include "overloaded.hpp"
#include "party.hpp"
#include "red_light/red_light.hpp"
#include "screen.hpp"
#include "splash.hpp"
#include "view.hpp"

namespace arcade {
namespace {

constexpr std::uint16_t kPort = 8080;
const std::string kVoteButton = "vote-";  // followed by the game's index

class Arcade {
public:
    Arcade(net::Server& server, Screen& screen, std::vector<const GameInfo*> games)
        : server_(server),
          screen_(screen),
          games_(std::move(games)),
          party_(static_cast<int>(games_.size())),
          view_(screen, games_, "http://" + net::local_ipv4() + ":" + std::to_string(kPort)),
          splash_(screen) {
        audio::play(audio::Song::None);  // the lobby music starts after the logo
        splash_.play(Splash::Kind::Intro);
    }

    void handle(const net::Event& event) {
        std::visit(Overloaded{
            [&](const net::PlayerJoined& e) { join(e.id); },
            [&](const net::PlayerLeft& e) { leave(e.id); },
            [&](const net::FormInput& e) {
                party_.set_look(e.id, read_look(e));
                if (e.control == kStartButton) party_.start(e.id);  // ignored unless it's the host
            },
            [&](const net::ButtonInput& e) {
                if (e.down && e.control.starts_with(kVoteButton)) vote(e.id, e.control.substr(kVoteButton.size()));
            },
            [](const net::StickInput&) {},
        }, event);
        if (game_) game_->handle(event);
    }

    void read_keyboard() {
        if (IsKeyPressed(KEY_M)) audio::toggle_mute();
        if (IsKeyPressed(KEY_SPACE) && !game_) end_splash();
        if (IsKeyPressed(KEY_BACKSPACE)) party_.finish(std::nullopt);
        if (IsKeyPressed(KEY_K) && !party_.members().contains(kKeyboard)) party_.add(kKeyboard);
        if (IsKeyPressed(KEY_ENTER)) party_.start(kKeyboard);
        for (int i = 0; i < static_cast<int>(games_.size()); ++i) {
            if (IsKeyPressed(KEY_ONE + i)) vote(kKeyboard, std::to_string(i));
        }
    }

    void update(float dt) {
        const float left = party_.vote_time_left();
        party_.update(dt);
        // The last five seconds of the voting tick
        if (party_.phase() == Phase::Voting && left <= 5 && std::ceil(left) != std::ceil(party_.vote_time_left())) {
            audio::play(audio::Sound::Tick);
        }
        follow_phase();
        if (splash_.playing()) {
            splash_.update(dt);
            if (!splash_.playing()) end_splash();
        }
        if (!game_) return;
        game_->update(dt);
        if (game_->over()) {
            party_.finish(game_->winner());
            follow_phase();
        }
    }

    void draw(float dt) {
        if (game_) game_->draw();
        else if (splash_.playing()) splash_.draw([&] { view_.draw_inside(party_, dt); });
        else view_.draw(party_, dt);
    }

private:
    // Starts or ends the game and updates the phones when the party moved on.
    void follow_phase() {
        if (party_.phase() == shown_phase_) return;
        const bool round_over = shown_phase_ == Phase::Playing;
        shown_phase_ = party_.phase();
        splash_.stop();  // the host was quicker than the logo
        switch (shown_phase_) {
            case Phase::Lobby:  // after a round: the logo first, then the music
                if (round_over) {
                    audio::play(audio::Song::None);
                    splash_.play(Splash::Kind::Quick);
                } else {
                    audio::play(audio::Song::Lobby);
                }
                break;
            case Phase::Voting: audio::play(audio::Song::Voting); break;
            case Phase::Chosen:
                audio::play(audio::Song::None);
                audio::play(audio::Sound::Slam);
                break;
            case Phase::Playing: break;  // the game chooses its own music
        }
        if (shown_phase_ == Phase::Playing) {
            game_ = games_[static_cast<std::size_t>(party_.chosen())]->create(server_, screen_, party_.seats());
            return;  // from here the game tells its players' phones what to show
        }
        game_.reset();
        for (const auto& [id, member] : party_.members()) send_screen(id);
    }

    // The logo is over or skipped. Phones could join and choose all the time it played.
    void end_splash() {
        splash_.stop();
        if (party_.phase() == Phase::Lobby) audio::play(audio::Song::Lobby);
    }

    void join(net::PlayerId id) {
        if (party_.add(id)) {
            if (party_.phase() == Phase::Lobby) audio::play(audio::Sound::Join);
            send_screen(id);
        } else {
            waiting_.push_back(id);
            server_.set_layout(id, net::Layout{}.label("The arcade is full.\nYou'll join when someone leaves."));
        }
    }

    void leave(net::PlayerId id) {
        const auto old_host = party_.host();
        party_.remove(id);
        std::erase(waiting_, id);
        if (!waiting_.empty() && party_.members().size() < Party::kMaxPlayers) {
            const net::PlayerId next = waiting_.front();
            waiting_.erase(waiting_.begin());
            join(next);
        }
        // The new host needs a START button
        if (party_.host() && party_.host() != old_host && party_.phase() == Phase::Lobby) send_screen(*party_.host());
    }

    void vote(net::PlayerId id, const std::string& number) {
        int game = -1;
        std::from_chars(number.data(), number.data() + number.size(), game);
        if (party_.phase() == Phase::Voting) audio::play(audio::Sound::Vote);
        party_.vote(id, game);
        send_vote_status(id);
    }

    void send_vote_status(net::PlayerId id) {
        const auto it = party_.members().find(id);
        if (it == party_.members().end() || party_.phase() != Phase::Voting) return;
        const auto& choice = it->second.vote;
        server_.send_status(id, choice ? "Your vote: " + std::string(games_[static_cast<std::size_t>(*choice)]->name)
                                       : "What do you want to play?");
    }

    // Shows one phone the right screen for the current phase.
    void send_screen(net::PlayerId id) {
        const auto it = party_.members().find(id);
        if (it == party_.members().end()) return;
        const Look& look = it->second.look;

        switch (party_.phase()) {
            case Phase::Lobby: {
                const bool is_host = party_.host() == id;
                server_.set_layout(id, lobby_layout(look, is_host));
                server_.send_status(id, is_host ? "You're the HOST" : "You're in! Waiting for the host");
                break;
            }
            case Phase::Voting: {
                net::Layout layout;
                layout.set_title("VOTE");
                for (std::size_t i = 0; i < games_.size(); ++i) {
                    layout.button(kVoteButton + std::to_string(i), std::string(games_[i]->name), net::ButtonStyle::Tap,
                                  net::Size::Big,
                                  std::string(kColors[static_cast<std::size_t>(games_[i]->color)].css));
                }
                server_.set_layout(id, layout);
                send_vote_status(id);
                break;
            }
            case Phase::Chosen: {
                const GameInfo& game = *games_[static_cast<std::size_t>(party_.chosen())];
                net::Layout layout;
                layout.label(std::string(game.name) + "\n\n" + std::string(game.controls));
                server_.set_layout(id, layout);
                server_.send_status(id, "Get ready!");
                break;
            }
            case Phase::Playing:  // joined during a round: choose a character while waiting
                server_.set_layout(id, lobby_layout(look, false));
                server_.send_status(id, "A round is going on. You're in the next one!");
                break;
        }
    }

    net::Server& server_;
    Screen& screen_;
    std::vector<const GameInfo*> games_;
    Party party_;
    View view_;
    Splash splash_;
    std::unique_ptr<MiniGame> game_;  // only while playing
    Phase shown_phase_ = Phase::Lobby;
    std::vector<net::PlayerId> waiting_;  // phones that joined while it was full
};

void run() {
    net::ThreadSafeQueue<net::Event> events;
    net::Server server(kPort, ARCADE_WEB_ROOT, events);
    server.start();

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(Screen::kWidth, Screen::kHeight, "JayJan Arcade");
    SetTargetFPS(60);
    const audio::Device sound;

    {  // everything that draws must be destroyed before CloseWindow()
        Screen screen;
        // To add a game to the arcade, add it here
        Arcade arcade(server, screen, {&red_light::info(), &crater::info(), &bamboom::info(), &light_fingers::info(),
                                         &hook_hope::info()});

        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
            while (auto event = events.try_pop()) arcade.handle(*event);
            arcade.read_keyboard();

            // The cap keeps a slow frame from moving anything too far
            const float dt = std::min(GetFrameTime(), 0.05f);
            arcade.update(dt);
            arcade.draw(dt);
        }
    }

    CloseWindow();
    server.stop();
}

}  // namespace
}  // namespace arcade

int main() {
    try {
        arcade::run();
    } catch (const std::exception& e) {
        // Most likely: another arcade is still running and using the port.
        std::cerr << "Could not run the arcade: " << e.what() << "\n";
        return 1;
    }
}
