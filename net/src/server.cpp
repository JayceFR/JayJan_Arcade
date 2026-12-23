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

using asio::ip::tcp;

namespace {
class session : public std::enable_shared_from_this<session> {
public:
    session(tcp::socket socket) : socket_(std::move(socket)) {}

    void start() {
        std::cout << "Somone connected!" << std::endl;
        do_read();
    }

    ~session() { std::cout << "Connection closed" << std::endl; }

private:
    void do_read() {
        auto self(shared_from_this());
        socket_.async_read_some(asio::buffer(data_, max_length),
                                [this, self](std::error_code ec, std::size_t length) {
                                    if (!ec) {
                                        do_write(length);
                                    }
                                });
    }

    void do_write(std::size_t length) {
        auto self(shared_from_this());
        asio::async_write(socket_, asio::buffer(data_, length),
                          [this, self](std::error_code ec, std::size_t /*length*/) {
                              if (!ec) {
                                  do_read();
                              }
                          });
    }

    tcp::socket socket_;
    enum { max_length = 1024 };
    char data_[max_length];
};
}  // namespace

namespace net {
Server::Server(std::uint16_t port, std::filesystem::path web_root, ThreadSafeQueue<Event>& events)
    : port_(port),
      web_root_(std::move(web_root)),
      events_(events),
      io_(),
      acceptor_(io_, tcp::endpoint(tcp::v4(), port_)) {}

Server::~Server() {
    stop();
}

void Server::start() {
    std::cout << "[net] Server started! (port " << port_ << ", web root " << web_root_ << ")\n";
    accept();
    thread_ = std::thread([this]() { io_.run(); });
}

void Server::accept() {
    acceptor_.async_accept([this](std::error_code ec, tcp::socket socket) {
        // acceptor closed, we are shutting down.
        if (ec == asio::error::operation_aborted) return;
        if (!ec) {
            std::make_shared<session>(std::move(socket))->start();
        }
        accept();
    });
}

void Server::stop() {
    io_.stop();
    if (thread_.joinable()) {
        thread_.join();
    }
}

}  // namespace net
