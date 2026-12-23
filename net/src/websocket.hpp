#pragma once
// Minimal WebSocket (RFC 6455): the handshake and frame encoding/decoding.
// Pure functions, no networking, easy to test.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace net::ws {

// --- Handshake (RFC 6455 section 4) ----------------------------------------

std::array<std::uint8_t, 20> sha1(std::string_view data);
std::string base64_encode(std::span<const std::uint8_t> data);

// base64(sha1(client_key + magic GUID)): proves to the browser we speak WebSocket.
std::string accept_key(std::string_view client_key);

// The full "101 Switching Protocols" response.
std::string handshake_response(std::string_view client_key);

// --- Frames (RFC 6455 section 5) --------------------------------------------

enum class Opcode : std::uint8_t {
    Continuation = 0x0,
    Text = 0x1,
    Binary = 0x2,
    Close = 0x8,
    Ping = 0x9,
    Pong = 0xA,
};

struct Frame {
    bool fin = true;              // last fragment of a message?
    Opcode opcode = Opcode::Text;
    std::string payload;          // already unmasked
};

enum class ParseStatus { Ok, NeedMore, Error };

struct ParseResult {
    ParseStatus status = ParseStatus::NeedMore;
    Frame frame;
    std::size_t consumed = 0;  // bytes used from the input (when Ok)
};

// Decodes ONE frame sent by a browser from the front of `bytes`.
// TCP may deliver half a frame (NeedMore) or several frames at once (call again
// after removing `consumed` bytes).
ParseResult parse_client_frame(std::span<const std::uint8_t> bytes,
                               std::size_t max_payload = 64 * 1024);

// Encodes a server -> browser frame (servers never mask).
std::string make_frame(Opcode opcode, std::string_view payload);

}  // namespace net::ws
