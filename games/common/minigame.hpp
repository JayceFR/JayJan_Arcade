#pragma once
// What the arcade needs to know about a game.
//
// The arcade owns the lobby, the voting, the wins and the connection to the phones.
// A game only exists while it's being played: it's created with everyone who plays,
// runs one round (its own countdown, the game, its own winner screen), and is then
// destroyed. To add a game, make one of these and list it in arcade/main.cpp.

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "look.hpp"
#include "net/events.hpp"
#include "net/server.hpp"

class Screen;

// Somebody who plays this round.
struct Seat {
    net::PlayerId id;
    Look look;
};

inline constexpr net::PlayerId kKeyboard = 0;  // the test player on the laptop itself

class MiniGame {
public:
    virtual ~MiniGame() = default;  // virtual, or deleting through a MiniGame* goes wrong

    // Input from the phones, and players leaving. Events from people who aren't in this
    // round can come in too: ignore them.
    virtual void handle(const net::Event& event) = 0;
    virtual void update(float dt) = 0;
    virtual void draw() = 0;

    virtual bool over() const = 0;  // the winner screen is done too: back to the lobby
    virtual std::optional<net::PlayerId> winner() const = 0;  // empty = nobody
};

// The card in the voting screen, and how to start the game.
struct GameInfo {
    std::string_view name;
    std::string_view goal;      // one line each
    std::string_view controls;
    int color;                  // index into kColors
    std::vector<std::string_view> art;         // lines of the same length
    std::vector<std::string_view> art_colors;  // same shape: a digit is an index into kColors.
                                               // Empty = everything in the game's own colour

    std::unique_ptr<MiniGame> (*create)(net::Server& server, Screen& screen, const std::vector<Seat>& seats);
};
