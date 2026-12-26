// Checks for Exercise 9, part 1. Run:  ./build/debug/audio/audio_tests
//
// Passing here is not enough: a wrong memory order often still works by luck on a PC.
// Run it with ThreadSanitizer too (see the tsan preset), which finds it for sure when
// the two threads aren't synchronised properly.

#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

#include "audio/ring_buffer.hpp"

namespace {

bool all_ok = true;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (!ok) all_ok = false;
}

void one_thread() {
    std::cout << "One thread\n";
    audio::RingBuffer<int, 4> ring;
    check(!ring.try_pop(), "starts empty");
    check(ring.try_push(1) && ring.try_push(2), "takes items");
    check(ring.try_pop() == 1 && ring.try_pop() == 2 && !ring.try_pop(), "gives them back, oldest first");

    bool all_fit = true;
    for (int i = 0; i < 4; ++i) all_fit = ring.try_push(i) && all_fit;
    check(all_fit, "a capacity of 4 really holds 4");
    check(!ring.try_push(99), "says no when it's full");
    check(ring.try_pop() == 0 && ring.try_push(4), "has room again after a pop");
    bool in_order = true;
    for (int i = 1; i <= 4; ++i) in_order = ring.try_pop() == i && in_order;
    check(in_order && !ring.try_pop(), "a refused item didn't overwrite anything");

    bool wraps = true;
    for (int i = 0; i < 1000; ++i) wraps = ring.try_push(i) && ring.try_push(-i) && ring.try_pop() == i && ring.try_pop() == -i && wraps;
    check(wraps, "still works after going round many times");
}

void two_threads() {
    std::cout << "\nTwo threads\n";
    struct Item {  // the parts must always belong together
        std::uint64_t number, twice;
    };
    constexpr std::uint64_t kCount = 300'000;
    audio::RingBuffer<Item, 8> ring;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    const auto too_late = [&] { return std::chrono::steady_clock::now() > deadline; };

    std::thread producer([&] {
        for (std::uint64_t i = 0; i < kCount; ++i) {
            while (!ring.try_push({i, i * 2})) {
                if (too_late()) return;
                std::this_thread::yield();
            }
        }
    });
    std::uint64_t received = 0;
    bool in_order = true, whole = true;
    while (received < kCount && !too_late()) {
        const auto item = ring.try_pop();
        if (!item) {
            std::this_thread::yield();
            continue;
        }
        in_order = in_order && item->number == received;
        whole = whole && item->twice == item->number * 2;
        ++received;
    }
    producer.join();
    check(received == kCount, "every item arrives");
    check(in_order, "in the right order");
    check(whole, "and no item is half old, half new");
}

}  // namespace

int main() {
    one_thread();
    if (all_ok) two_threads();
    else std::cout << "\nTwo threads: skipped until the checks above pass\n";
    std::cout << (all_ok ? "\nAll good.\n" : "\nNot there yet: see FAIL above.\n");
    return all_ok ? 0 : 1;
}
