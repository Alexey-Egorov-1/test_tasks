#pragma once

#include "common.hpp"

namespace eventbus {

template <typename Event>
class SyncEventBus {
public:
    SyncEventBus() = default;
    ~SyncEventBus() = default;

    template <EventCallback<Event> F>
    void subscribe(F&& f) {
        subscribers_.emplace_back(std::forward<F>(f));
    }

    void publish(const Event& event) const noexcept {
        for (auto& cb : subscribers_) {

            // if we want that one subscriber’s failure does not affect others.
            try {
                cb(event);
            } catch (const std::exception& e) {
                std::cerr << "[SyncEventBus] subscriber exception: " << e.what() << '\n';
            } catch (...) {
                std::cerr << "[SyncEventBus] subscriber unknown exception\n";
            }
        }
    }

private:
    // allows storage of any callable matching the EventCallback concept
    std::vector<std::function<void(const Event&)>> subscribers_;
};

} // namespace eventbus
