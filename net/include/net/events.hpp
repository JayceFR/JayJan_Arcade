#pragma once
// The "contract" between the network thread and the game.
// The network side produces these; the game side consumes them.
// Games never see sockets, HTTP, WebSockets or JSON: only these events.

#include <cstdint>
#include <map>
#include <string>
#include <variant>

namespace net {

using PlayerId = std::uint32_t;

struct PlayerJoined {
    PlayerId id;
};

struct PlayerLeft {
    PlayerId id;
};

// A button from the current Layout was pressed (down = true) or released.
// Tap and hold buttons both send down + up: the game decides what it means.
struct ButtonInput {
    PlayerId id;
    std::string control;  // the button's id from the Layout
    bool down;
};

// A joystick moved. x and y are in [-1, 1]: x right = +1, y DOWN = +1
// (same direction as screen / raylib coordinates). Released = (0, 0).
struct StickInput {
    PlayerId id;
    std::string control;
    float x;
    float y;
};

// A submit button was pressed: the value of every field on the phone.
// Text fields give their text; choices give the selected index ("0", "1", ...).
struct FormInput {
    PlayerId id;
    std::string control;  // the submit button's id
    std::map<std::string, std::string> values;
};

// A std::variant holds exactly one of these types at a time.
// Use std::visit (see games/button_demo/main.cpp) to handle each case.
using Event = std::variant<PlayerJoined, PlayerLeft, ButtonInput, StickInput, FormInput>;

}  // namespace net
