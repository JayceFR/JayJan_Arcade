#pragma once
// The lobby on the phones, shared by all games.
//
// The phone remembers what was chosen and sends it again whenever a lobby opens, so
// players keep their character in every game.

#include "look.hpp"
#include "net/events.hpp"
#include "net/layout.hpp"

// The control id of the host's START button.
inline constexpr const char* kStartButton = "start";

// Name, character, colour and hat. The host also gets a START button.
net::Layout lobby_layout(const Look& look, bool is_host);

// Reads the answers from that layout. The phone sends them after every change.
Look read_look(const net::FormInput& form);
