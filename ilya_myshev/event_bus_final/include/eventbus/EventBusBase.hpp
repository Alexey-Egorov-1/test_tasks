#pragma once
#include <iostream>
#include <unordered_map>
#include <typeindex>
#include <vector>
#include <functional>
#include <mutex>

namespace eventbus {

class EventBusBase {
protected:
    struct SubscriptionHandle {
        std::type_index type;
        std::size_t id;
    };

    std::unordered_map<std::type_index, std::unordered_map<std::size_t, std::function<void(const void*)>>> subscribers_;
    std::atomic<std::size_t> next_id_{0};
    mutable std::mutex mutex_;

    std::function<void(const std::exception&)> error_handler_ =
        [](const std::exception& e) {
            std::cerr << "[EventBus] callback exception: " << e.what() << "\n";
        };

public:
    virtual ~EventBusBase() = default;

    template<typename Event>
    SubscriptionHandle subscribe(std::function<void(const Event&)> callback) {        
        std::lock_guard<std::mutex> lock(mutex_);
        auto type = std::type_index(typeid(Event));
        std::size_t id = next_id_++;

        subscribers_[type][id] = [cb = std::move(callback)](const void* e) {
            cb(*static_cast<const Event*>(e));
        };

        return SubscriptionHandle{type, id};
    }

    void unsubscribe(const SubscriptionHandle& handle) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subscribers_.find(handle.type);
        if (it != subscribers_.end()) {
            it->second.erase(handle.id);
        }
    }

    template<typename Event>
    size_t subscriber_count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subscribers_.find(std::type_index(typeid(Event)));
        return it == subscribers_.end() ? 0 : it->second.size();
    }

    void setErrorHandler(std::function<void(const std::exception&)> handler) {
        error_handler_ = std::move(handler);
    }
};

} // namespace eventbus
