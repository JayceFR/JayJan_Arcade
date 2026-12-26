#pragma once
// EXERCISE 9, part 1: a lock-free queue between exactly two threads.
//
//   game thread --try_push--> [ . . 3 4 5 . . . ] --try_pop--> audio thread
//                                   ^     ^
//                                 read   write
//
// Only the game thread pushes and only the audio thread pops. That is what makes it
// possible without a mutex: each position has just ONE thread that ever changes it.
//
// Rules for both functions, because the audio thread may never wait:
//   no mutex, no new/delete (so no std::vector or std::queue), no waiting loops.
//
// Check it with:  ./build/debug/audio/audio_tests

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <type_traits>

namespace audio {

template <typename T, std::size_t Capacity>
class RingBuffer {
    // Simple structs only: copying a std::string, for example, could allocate memory.
    static_assert(std::is_trivially_copyable_v<T>);

public:
    // GAME thread only. Returns false if the buffer is full (the item is then dropped).
    bool try_push([[maybe_unused]] const T& item) {
        const std::size_t push = push_pos_.load(std::memory_order::relaxed);
        const std::size_t pop = pop_pos_.load(std::memory_order::acquire);

        if (push - pop == Capacity) {
            return false;  // full
        }

        array[push % Capacity] = item;

        push_pos_.store(push + 1, std::memory_order::release);

        return true;
    }

    // AUDIO thread only. Returns the oldest item, or std::nullopt if it's empty.
    std::optional<T> try_pop() {
        const std::size_t pop = pop_pos_.load(std::memory_order::relaxed);
        const std::size_t push = push_pos_.load(std::memory_order::acquire);

        if (push - pop == 0) {
            return std::nullopt;  // empty
        }
        T ret = array[pop_pos_ % Capacity];

        pop_pos_.store(pop + 1, std::memory_order::release);

        return ret;
    }

private:
    std::atomic<std::size_t> pop_pos_ = 0;   // Changed only by the audio thread.
    std::atomic<std::size_t> push_pos_ = 0;  // Changed only by the game thread.
    std::array<T, Capacity> array;
};

}  // namespace audio
