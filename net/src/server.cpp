#include "net/server.hpp"

#include <iostream>
#include <utility>

// =============================================================================
// This file is yours to write. Suggested order: each step is runnable on its
// own, so you can test as you go.
//
// EXERCISE 2 — TCP accept loop
//   - start(): create an asio::ip::tcp::acceptor on port_, start an async
//     accept, then launch thread_ running io_.run().
//     (Look up asio::make_work_guard / why io_.run() returns when it has no work.)
//   - stop(): io_.stop(), then join thread_ if joinable.
//   - Test: `nc localhost 8080` should connect.
//
// EXERCISE 3 — HTTP
//   - Each connection: async_read_until "\r\n\r\n", parse the request line
//     ("GET /path HTTP/1.1") and headers.
//   - GET /  -> send web_root_/index.html with
//       "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: N\r\n\r\n"
//   - Anything else -> 404.
//   - Test: open http://localhost:8080 in a browser, then from your phone.
//   - Tip: a Session class owned by std::shared_ptr (enable_shared_from_this)
//     keeps the connection alive while async operations are pending.
//
// EXERCISE 4 — WebSocket handshake (RFC 6455, section 4)
//   - If GET /ws has "Upgrade: websocket", take Sec-WebSocket-Key,
//     append "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", SHA-1 it, base64 it,
//     reply "101 Switching Protocols" with Sec-WebSocket-Accept.
//   - You'll write small SHA-1 and base64 functions (good practice, ~100 lines;
//     test them against known values).
//
// EXERCISE 5 — WebSocket frames (RFC 6455, section 5)
//   - Read frame header: FIN/opcode, mask bit, payload length (7 / 16 / 64 bit),
//     4-byte mask, then unmask payload (client->server is always masked).
//   - Text "down" -> events_.push(ButtonDown{id}), "up" -> ButtonUp{id}.
//   - On connect push PlayerJoined, on close/error push PlayerLeft.
//   - Handle opcode 0x8 (close) and 0x9 (ping -> reply pong).
//
// Later: Server::send(PlayerId, text) so the game can talk back to phones
// (use asio::post to hop onto the network thread safely).
// =============================================================================

namespace net {

Server::Server(std::uint16_t port, std::filesystem::path web_root,
               ThreadSafeQueue<Event>& events)
    : port_(port), web_root_(std::move(web_root)), events_(events) {}

Server::~Server() { stop(); }

void Server::start() {
    // TODO (Exercise 2)
    std::cout << "[net] Server::start() not implemented yet (port " << port_
              << ", web root " << web_root_ << ")\n";
}

void Server::stop() {
    // TODO (Exercise 2)
}

}  // namespace net
