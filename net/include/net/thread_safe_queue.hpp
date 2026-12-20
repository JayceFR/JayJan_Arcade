#pragma once
// =============================================================================
// EXERCISE 1: implement this queue.
//
// The network thread calls push() whenever a phone sends something.
// The game (main) thread calls try_pop() in a loop every frame until it
// returns std::nullopt, handling each event.
//
// Two threads touch queue_ at the same time -> you need mutex_.
//
// Rules of thumb:
//   - hold the lock for as short as possible (never while drawing / sending)
//   - prefer std::lock_guard / std::scoped_lock over manual lock()/unlock()
//
// How to check it: run the `tsan` preset build and press SPACE in the demo.
// ThreadSanitizer will shout if there's a data race.
//
// Bonus: add `T wait_pop()` that BLOCKS until an item is available, using a
// std::condition_variable. (The game loop doesn't need it, but it's good
// practice and useful for tests.)
// =============================================================================

#include <mutex>
#include <optional>
#include <queue>

namespace net {

template <typename T>
class ThreadSafeQueue {
public:
    // Called from any thread.
    void push(T item) {
        // TODO: lock, then move `item` into queue_
        (void)item;
    }

    // Never blocks. Returns the oldest item, or std::nullopt if empty.
    std::optional<T> try_pop() {
        // TODO: lock, if empty return std::nullopt, else take front + pop
        return std::nullopt;
    }

private:
    std::mutex mutex_;
    std::queue<T> queue_;
};

}  // namespace net
