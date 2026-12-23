#pragma once

#include <asio.hpp>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include "net/events.hpp"
#include "net/layout.hpp"
#include "net/thread_safe_queue.hpp"

namespace net {

namespace detail {
class Session;  // one phone connection; defined in server.cpp
}

// Serves the phone controller page over HTTP and talks to phones over
// WebSockets, all on ONE port. Runs on its own background thread.
//
// Usage from a game:
//     ThreadSafeQueue<Event> events;
//     Server server(8080, "web", events);
//     server.start();          // returns immediately, network runs in background
//     ... game loop: while (auto e = events.try_pop()) { ... }
//     server.stop();
class Server {
public:
    Server(std::uint16_t port, std::filesystem::path web_root, ThreadSafeQueue<Event>& events);
    ~Server();

    // A server owns a thread and sockets: copying makes no sense.
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void start();
    void stop();

    std::uint16_t port() const { return port_; }

    // ---- Talking to phones: EXERCISE 6 (see server.cpp) --------------------
    // Called from the GAME thread. Must be safe while the network thread runs.

    // Every phone shows this layout, including phones that join later.
    void set_layout(const Layout& layout);
    // Only this phone shows this layout (e.g. a per-player screen).
    void set_layout(PlayerId player, const Layout& layout);
    // Short text shown at the top of this phone ("You're NEKO!").
    void send_status(PlayerId player, const std::string& text);
    // Buzz this phone (Android only; iPhones ignore it).
    void vibrate(PlayerId player, int milliseconds);

private:
    friend class detail::Session;

    void accept();

    // Called by a Session (on the NETWORK thread) once its phone has finished
    // the WebSocket handshake and become a player.
    void register_session(PlayerId id, std::weak_ptr<detail::Session> session);

    // EXERCISE 6: you'll need a couple of members here. Think about which
    // thread is allowed to touch each one.

    std::uint16_t port_;
    std::filesystem::path web_root_;
    ThreadSafeQueue<Event>& events_;
    PlayerId next_player_id_ = 1;  // 0 is the keyboard test player. Network thread only.
    std::map<PlayerId, std::weak_ptr<detail::Session>>
        player_session_map_;                              // Only used by network thread.
    std::optional<Layout> latest_layout_ = std::nullopt;  // Only used by network thread.

    // Order matters: members are constructed top-to-bottom and destroyed
    // bottom-to-top. acceptor_ needs io_, so io_ must come first. Destroying io_
    // destroys leftover Sessions, and ~Session() uses events_ and
    // player_session_map_, so those must be declared above io_.
    asio::io_context io_;  // Asio's event loop
    std::thread thread_;   // the network thread that runs io_.run()
    asio::ip::tcp::acceptor acceptor_;
};

// Returns this machine's LAN IPv4 address (e.g. "192.168.1.23"), or
// "127.0.0.1" if none found. Used to show the join URL on screen.
std::string local_ipv4();

}  // namespace net
