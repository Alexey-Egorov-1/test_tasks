#pragma once
#include "common.hpp"

namespace eventbus {


template <typename Event>
class AsyncEventBus {
public:
    template <EventCallback<Event> F>
    void subscribe(F&& f) {
        subscribers_.emplace_back(std::forward<F>(f));
    }

    void publish(const Event& event) {
        std::lock_guard lock(mutex_);
        queue_.push(event);
    }

    void dispatch() {
        std::queue<Event> localQueue;
        {
            std::lock_guard lock(mutex_);
            std::swap(localQueue, queue_);
        }

        while (!localQueue.empty()) {
            const Event& event = localQueue.front();
            for (auto& cb : subscribers_) {
                cb(event);
            }
            localQueue.pop();
        }
    }

private:
    std::mutex mutex_;
    std::vector<std::function<void(const Event&)>> subscribers_;
    std::queue<Event> queue_;
};


} // namespace eventbus
