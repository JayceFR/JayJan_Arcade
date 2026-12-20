#pragma once
// The "contract" between the network thread and the game.
// The network side produces these; the game side consumes them.
// Games never see sockets, HTTP or WebSockets — only these events.

#include <cstdint>
#include <variant>

namespace net {

using PlayerId = std::uint32_t;

struct PlayerJoined { PlayerId id; };
struct PlayerLeft   { PlayerId id; };
struct ButtonDown   { PlayerId id; };
struct ButtonUp     { PlayerId id; };

// A std::variant holds exactly one of these types at a time.
// Use std::visit (see games/button_demo/main.cpp) to handle each case.
using Event = std::variant<PlayerJoined, PlayerLeft, ButtonDown, ButtonUp>;

}  // namespace net
