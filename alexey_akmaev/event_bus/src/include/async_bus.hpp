#pragma once

#include <thread>
#include <atomic>
#include "spsc_queue.hpp"
#include "subscriber_storage.hpp"

namespace event_bus {
namespace detail {
    template<typename Event>
    class alignas(64) AsyncChannel : SubscriberStorage<Event> {
        using Base = SubscriberStorage<Event>;
        SPSCQueue<Event, 1024> queue_;

    public:
        using Base::subscribe;

        template<typename... Args>
        bool publish_emplace(Args&&... args) noexcept {
            return queue_.emplace(std::forward<Args>(args)...);
        }

        void dispatch() noexcept {
            while (queue_.pop_and_visit([this](Event& ev) noexcept {
                void* s_ptr = this->storage_.data();
                for (std::size_t i = 0; i < this->subs_count_; ++i) {
                    this->subs_[i].invoke(s_ptr, i, ev);
                }
            })) {}
        }
    };
} // namespace detail

template<typename... Events>
class AsyncBus {
    static_assert(sizeof...(Events) > 0, "EventBus must handle at least one event type.");
    static_assert(detail::are_unique<Events...>::value, "Duplicate event types detected.");

    std::tuple<detail::AsyncChannel<Events>...> channels_;
public:
    template<typename Event, typename F>
    void subscribe(F&& f) noexcept {
        std::get<detail::AsyncChannel<Event>>(channels_).subscribe(std::forward<F>(f));
    }

    template<typename Event, typename... Args>
    bool publish(Args&&... args) noexcept {
        auto& ch = std::get<detail::AsyncChannel<Event>>(channels_);
        return ch.publish_emplace(std::forward<Args>(args)...);
    }

    template<typename T>
    bool publish(T&& ev) noexcept {
        using EventType = std::decay_t<T>;
        return std::get<detail::AsyncChannel<EventType>>(channels_).publish_emplace(std::forward<T>(ev));
    }

    void dispatch() noexcept {
        std::apply([](auto&... ch) { (ch.dispatch(), ...); }, channels_);
    }
};

} // namespace event_bus
