#pragma once

#include <asio.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <thread>

#include "net/events.hpp"
#include "net/thread_safe_queue.hpp"

namespace net {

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

private:
    void accept();

    std::uint16_t port_;
    std::filesystem::path web_root_;
    ThreadSafeQueue<Event>& events_;
    PlayerId next_player_id_ = 1;  // 0 is the keyboard test player. Network thread only.

    // Order matters: members are constructed top-to-bottom and destroyed
    // bottom-to-top. acceptor_ needs io_, so io_ must come first.
    asio::io_context io_;  // Asio's event loop
    std::thread thread_;   // the network thread that runs io_.run()
    asio::ip::tcp::acceptor acceptor_;
};

// Returns this machine's LAN IPv4 address (e.g. "192.168.1.23"), or
// "127.0.0.1" if none found. Used to show the join URL on screen.
std::string local_ipv4();

}  // namespace net
