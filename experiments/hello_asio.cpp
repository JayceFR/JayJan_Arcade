// Smallest possible Asio program: wait 1 second asynchronously.
// Build:  cmake --build --preset debug
// Run:    ./build/debug/experiments/hello_asio

#include <asio.hpp>
#include <chrono>
#include <iostream>

int main() {
    asio::io_context io;  // the event loop

    asio::steady_timer timer(io, std::chrono::seconds(5));

    std::cout << "Program started" << std::endl;
    timer.wait();

    std::cout << "Done waiting";
}
