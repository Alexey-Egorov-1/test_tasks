#pragma once
#include "EventBusBase.hpp"
#include <queue>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <memory>
#include <vector>

namespace eventbus {

class EventBusMultithreadAsync : public EventBusBase {
    struct QueuedEvent {
        std::type_index type{ typeid(void) };
        std::shared_ptr<void> data{ nullptr };

        QueuedEvent() = default;
        QueuedEvent(std::type_index t, std::shared_ptr<void> d)
            : type(t), data(std::move(d)) {}
    };

    std::queue<QueuedEvent> queue_;
    std::condition_variable cv_;
    std::atomic<bool> running_{false};
    std::vector<std::thread> workers_;

public:
    EventBusMultithreadAsync() = default;
    ~EventBusMultithreadAsync() { stop(); }

    template<typename Event>
    void publish(const Event& event) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push(QueuedEvent{
                std::type_index(typeid(Event)),
                std::make_shared<Event>(event)
            });
        }
        cv_.notify_one();
    }

    void run(std::size_t thread_count = 1) {
        if (running_) return;
        running_ = true;
        workers_.reserve(thread_count);
        for (std::size_t i = 0; i < thread_count; ++i) {
            workers_.emplace_back([this] {
                while (running_) {
                    QueuedEvent item;
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        cv_.wait(lock, [this] { return !queue_.empty() || !running_; });
                        if (!running_) break;
                        item = std::move(queue_.front());
                        queue_.pop();
                    }

                    auto it = subscribers_.find(item.type);
                    if (it != subscribers_.end()) {
                        for (auto &callback : it->second){
                            try {
                                callback.second(item.data.get());
                            } catch (const std::exception& e) {
                                error_handler_(e);
                            } catch (...) {
                                error_handler_(std::runtime_error("Unknown exception in subscriber"));
                            }
                        }
                    }
                }
            });
        }
    }

    void stop() {
        if (!running_) return;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            running_ = false;
        }
        cv_.notify_all();
        for (auto &t : workers_) {
            if (t.joinable())
                t.join();
        }
        workers_.clear();
    }
};

} // namespace eventbus
