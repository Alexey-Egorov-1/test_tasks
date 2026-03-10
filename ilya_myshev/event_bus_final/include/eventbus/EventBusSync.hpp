#pragma once
#include "EventBusBase.hpp"

namespace eventbus {

class EventBusSync : public EventBusBase {
public:
    template<typename Event>
    void publish(const Event& event) {
        std::unordered_map<std::size_t, std::function<void(const void*)>> callbacksMap;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = subscribers_.find(std::type_index(typeid(Event)));
            if (it != subscribers_.end())
                callbacksMap = it->second;
        }
        for (auto &cb : callbacksMap) {
            try {
                cb.second(&event);
            } catch (const std::exception& e) {
                error_handler_(e);
            } catch (...) {
                error_handler_(std::runtime_error("Unknown exception in subscriber"));
            }
        }
    }
};

} // namespace eventbus
