#pragma once
#include "EventBusBase.hpp"
#include <queue>
#include <thread>
#include <atomic>
#include <vector>

namespace eventbus {

class EventBusAsync : public EventBusBase {
    struct QueuedEvent {
        std::type_index type{ typeid(void) };
        std::shared_ptr<void> data{ nullptr };

        QueuedEvent() = default;
        QueuedEvent(std::type_index t, std::shared_ptr<void> d)
            : type(t), data(std::move(d)) {}
    };

    std::queue<QueuedEvent> queue_;

public:

    template<typename Event>
    void publish(const Event& event) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push(QueuedEvent{
                std::type_index(typeid(Event)),
                std::make_shared<Event>(event)
            });
        }
    }

    //handle events in the thread calling the function dispatch.
    void dispatch(std::atomic_bool& stop_token) {
        while (!stop_token) {
            QueuedEvent item;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (queue_.empty()) break;
                item = std::move(queue_.front());
                queue_.pop();
            }
            auto it = subscribers_.find(item.type);
            if (it != subscribers_.end()) {
                for (auto &callback : it->second) {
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
    }
};

} // namespace eventbus
