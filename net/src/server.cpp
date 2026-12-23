#include "net/server.hpp"

#include <array>
#include <deque>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "http.hpp"
#include "protocol.hpp"
#include "websocket.hpp"

using asio::ip::tcp;

namespace net {

namespace {  // private to this file

std::optional<std::string> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream contents;
    contents << in.rdbuf();
    return contents.str();
}

}  // namespace

namespace detail {

class Session : public std::enable_shared_from_this<Session> {
public:
    Session(tcp::socket socket, Server& server)
        : socket_(std::move(socket)),
          server_(server),
          events_(server.events_),
          web_root_(server.web_root_),
          next_player_id_(server.next_player_id_) {}

    ~Session() {
        if (is_player_) {
            std::cout << "[net] player " << id_ << " left\n";
            events_.push(PlayerLeft{id_});
            server_.player_session_map_.erase(id_);  // our weak_ptr there is now useless
        }
    }

    void start() { read_request(); }

    // Sends a text message (JSON) to this phone.
    // NETWORK THREAD ONLY: like everything else in a Session.
    void send_text(const std::string& text) {
        if (is_player_) send(ws::make_frame(ws::Opcode::Text, text));
    }

    PlayerId id() const { return id_; }

private:
    // ---- HTTP ---------------------------------------------------------------

    void read_request() {
        auto self = shared_from_this();
        asio::async_read_until(
            socket_, request_buf_, "\r\n\r\n",
            [this, self](std::error_code ec, std::size_t header_size) {
                if (ec) return;  // disconnected, or headers bigger than request_buf_ allows

                // async_read_until may read PAST the blank line. Split the
                // buffer into the headers and any extra bytes.
                const auto data = request_buf_.data();
                const std::string headers(asio::buffers_begin(data),
                                          asio::buffers_begin(data) + header_size);
                frame_buf_.assign(asio::buffers_begin(data) + header_size, asio::buffers_end(data));
                request_buf_.consume(request_buf_.size());

                handle_request(headers);
            });
    }

    void handle_request(const std::string& text) {
        const auto request = http::parse_request(text);
        if (!request) {
            send_and_close(http::make_response(400, "Bad Request", "text/plain", "bad request\n"));
            return;
        }

        const bool wants_websocket =
            request->path == "/ws" && http::to_lower(request->header("upgrade")) == "websocket";

        if (request->method == "GET" && wants_websocket) {
            const std::string key = request->header("sec-websocket-key");
            if (key.empty()) {
                send_and_close(
                    http::make_response(400, "Bad Request", "text/plain", "missing key\n"));
                return;
            }
            upgrade_to_websocket(key);
            return;
        }

        // Only serve exact paths we know: never build file paths from user
        // input (think "GET /../../etc/passwd").
        if (request->method == "GET" && (request->path == "/" || request->path == "/index.html")) {
            if (const auto page = read_file(web_root_ / "index.html")) {
                send_and_close(http::make_response(200, "OK", "text/html; charset=utf-8", *page));
            } else {
                std::cerr << "[net] could not read " << web_root_ / "index.html" << "\n";
                send_and_close(http::make_response(500, "Internal Server Error", "text/plain",
                                                   "index.html missing\n"));
            }
            return;
        }

        send_and_close(http::make_response(404, "Not Found", "text/plain", "not found\n"));
    }

    // ---- WebSocket ----------------------------------------------------------

    void upgrade_to_websocket(const std::string& client_key) {
        send(ws::handshake_response(client_key));

        std::error_code ignored;
        socket_.set_option(tcp::no_delay(true), ignored);  // send small frames immediately

        id_ = next_player_id_++;
        is_player_ = true;
        events_.push(PlayerJoined{id_});
        std::cout << "[net] player " << id_ << " joined from "
                  << socket_.remote_endpoint(ignored).address().to_string() << "\n";

        server_.register_session(id_, weak_from_this());

        if (process_frames()) read_frames();  // frame_buf_ may already hold bytes
    }

    void read_frames() {
        auto self = shared_from_this();
        socket_.async_read_some(
            asio::buffer(read_chunk_), [this, self](std::error_code ec, std::size_t n) {
                if (ec) return;  // phone gone: ~Session() pushes PlayerLeft
                frame_buf_.insert(frame_buf_.end(), read_chunk_.begin(), read_chunk_.begin() + n);
                if (process_frames()) read_frames();
            });
    }

    // Handles every complete frame in frame_buf_ (TCP can deliver several at
    // once, or half of one). Returns false if the connection should end.
    bool process_frames() {
        while (true) {
            const auto result = ws::parse_client_frame(frame_buf_);
            if (result.status == ws::ParseStatus::NeedMore) return true;
            if (result.status == ws::ParseStatus::Error) {
                close();
                return false;
            }
            frame_buf_.erase(frame_buf_.begin(),
                             frame_buf_.begin() + static_cast<std::ptrdiff_t>(result.consumed));
            if (!handle_frame(result.frame)) return false;
        }
    }

    bool handle_frame(const ws::Frame& frame) {
        switch (frame.opcode) {
            case ws::Opcode::Text:
                // Our JSON protocol lives inside WebSocket text messages.
                if (auto event = protocol::parse_phone_message(id_, frame.payload)) {
                    events_.push(std::move(*event));
                }
                return true;
            case ws::Opcode::Ping:
                send(ws::make_frame(ws::Opcode::Pong, frame.payload));
                return true;
            case ws::Opcode::Close:
                // Polite goodbye: echo a close frame, then hang up.
                close_after_send_ = true;
                send(ws::make_frame(ws::Opcode::Close, {}));
                return false;
            default:  // binary, pong, fragments: not used by our page
                return true;
        }
    }

    // ---- Writing ------------------------------------------------------------
    // Asio forbids two async_writes on one socket at the same time, so writes
    // wait in a queue and go out one by one. A deque is used because
    // push_back doesn't move existing elements, so the string being written
    // stays put in memory while async_write is still using it.

    void send(std::string bytes) {
        outbox_.push_back(std::move(bytes));
        if (outbox_.size() == 1) write_next();  // otherwise a write is already running
    }

    void send_and_close(std::string bytes) {
        close_after_send_ = true;
        send(std::move(bytes));
    }

    void write_next() {
        auto self = shared_from_this();
        asio::async_write(socket_, asio::buffer(outbox_.front()),
                          [this, self](std::error_code ec, std::size_t) {
                              if (ec) {
                                  close();
                                  return;
                              }
                              outbox_.pop_front();
                              if (!outbox_.empty())
                                  write_next();
                              else if (close_after_send_)
                                  close();
                          });
    }

    void close() {
        std::error_code ignored;
        socket_.shutdown(tcp::socket::shutdown_both, ignored);
        socket_.close(ignored);
    }

    tcp::socket socket_;
    Server& server_;  // outlives every session (sessions die inside io_, which Server owns)
    ThreadSafeQueue<Event>& events_;
    const std::filesystem::path& web_root_;  // owned by Server, which outlives sessions
    PlayerId& next_player_id_;               // owned by Server

    asio::streambuf request_buf_{8 * 1024};  // max header size we accept
    std::array<std::uint8_t, 1024> read_chunk_{};
    std::vector<std::uint8_t> frame_buf_;  // received bytes not yet parsed
    std::deque<std::string> outbox_;       // pending writes, front = in progress
    bool close_after_send_ = false;

    bool is_player_ = false;  // true once upgraded to WebSocket
    PlayerId id_ = 0;
};

}  // namespace detail

// ---- Server (your Exercise 2 code) -------------------------------------------

Server::Server(std::uint16_t port, std::filesystem::path web_root, ThreadSafeQueue<Event>& events)
    : port_(port),
      web_root_(std::move(web_root)),
      events_(events),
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
            std::make_shared<detail::Session>(std::move(socket), *this)->start();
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

// Called by the network thread.
void Server::register_session(PlayerId id, std::weak_ptr<detail::Session> session) {
    player_session_map_[id] = session;
    if (latest_layout_.has_value()) {
        if (auto sess = session.lock()) {
            sess->send_text(protocol::layout_message(latest_layout_.value()));
        }
    }
}

void Server::set_layout(const Layout& layout) {
    asio::post(io_, [this, layout]() {
        latest_layout_ = layout;
        for (auto it = player_session_map_.begin(); it != player_session_map_.end(); ++it) {
            if (auto sess = it->second.lock()) {
                sess->send_text(protocol::layout_message(layout));
            }
        }
    });
}

void Server::set_layout(PlayerId player, const Layout& layout) {
    asio::post(io_, [this, player, layout]() {
        if (player_session_map_.contains(player)) {
            if (auto sess = player_session_map_[player].lock()) {
                sess->send_text(protocol::layout_message(layout));
            }
        }
    });
}

void Server::send_status(PlayerId player, const std::string& text) {
    asio::post(io_, [this, player, text]() {
        if (player_session_map_.contains(player)) {
            if (auto sess = player_session_map_[player].lock()) {
                sess->send_text(protocol::status_message(text));
            }
        }
    });
}

void Server::vibrate(PlayerId player, int milliseconds) {
    asio::post(io_, [this, player, milliseconds]() {
        if (player_session_map_.contains(player)) {
            if (auto sess = player_session_map_[player].lock()) {
                sess->send_text(protocol::vibrate_message(milliseconds));
            }
        }
    });
}

}  // namespace net
