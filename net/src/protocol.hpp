#pragma once
// The JSON messages exchanged with the phone page (web/index.html).
// Pure functions, no networking, easy to test.
//
// laptop -> phone
//   {"type":"layout","title":"...","controls":[...]}
//   {"type":"status","text":"..."}
//   {"type":"vibrate","ms":200}
//
// phone -> laptop
//   {"type":"button","id":"walk","down":true}
//   {"type":"stick","id":"move","x":0.3,"y":-0.8}
//   {"type":"form","id":"ready","values":{"name":"Ben","character":"3"}}
//     id is the submit button, or "changed" after any change, or "restored" when the
//     phone filled in what it remembered from an earlier game

#include <optional>
#include <string>
#include <string_view>

#include "net/events.hpp"
#include "net/layout.hpp"

namespace net::protocol {

std::string layout_message(const Layout& layout);
std::string status_message(std::string_view text);
std::string vibrate_message(int milliseconds);

// Turns a message from player `id`'s phone into an Event.
// Returns std::nullopt for anything malformed or unknown (never throws).
std::optional<Event> parse_phone_message(PlayerId id, std::string_view text);

}  // namespace net::protocol
