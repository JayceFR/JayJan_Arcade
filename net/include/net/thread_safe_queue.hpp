#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>

namespace net {

template <typename T>
class ThreadSafeQueue {
public:
    void push(T item) {
        std::scoped_lock lock(mutex_);
        queue_.push(std::move(item));
        isEmpty_.notify_all();
    }

    // Never blocks. Returns the oldest item, or std::nullopt if empty.
    std::optional<T> try_pop() {
        std::scoped_lock lock(mutex_);
        if (queue_.empty()) {
            return std::nullopt;
        }
        T return_res = std::move(queue_.front());
        queue_.pop();
        return return_res;
    }

    // Waits for an item to be available in the queue.
    T wait_pop() {
        std::unique_lock lock(mutex_);
        isEmpty_.wait(lock, [&]() -> bool { return !queue_.empty(); });
        T return_res = std::move(queue_.front());
        queue_.pop();
        return return_res;
    }

private:
    std::mutex mutex_;
    std::queue<T> queue_;
    std::condition_variable isEmpty_;
};

}  // namespace net
