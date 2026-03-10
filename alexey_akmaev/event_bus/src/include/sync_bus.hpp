#pragma once

#include <tuple>
#include "subscriber_storage.hpp"

namespace event_bus {
namespace detail {
    template<typename Event>
    class SyncChannel : SubscriberStorage<Event> {
        using Base = SubscriberStorage<Event>;
    public:
        using Base::subscribe;

        template<typename... Args>
        void publish(Args&&... args) noexcept {
            Event ev(std::forward<Args>(args)...);
            void* s_ptr = this->storage_.data();
            for (std::size_t i = 0; i < this->subs_count_; ++i) {
                this->subs_[i].invoke(s_ptr, i, ev);
            }
        }

        void publish_obj(const Event& ev) noexcept {
            void* s_ptr = this->storage_.data();
            for (std::size_t i = 0; i < this->subs_count_; ++i) {
                this->subs_[i].invoke(s_ptr, i, ev);
            }
        }
    };
} // namespace detail

template<typename... Events>
class SyncBus {
    static_assert(sizeof...(Events) > 0, "EventBus must handle at least one event type.");
    static_assert(detail::are_unique<Events...>::value, "Duplicate event types detected.");

    std::tuple<detail::SyncChannel<Events>...> channels_;
public:
    template<typename Event, typename F>
    void subscribe(F&& f) noexcept {
        std::get<detail::SyncChannel<Event>>(channels_).subscribe(std::forward<F>(f));
    }

    template<typename Event, typename... Args>
    void publish(Args&&... args) noexcept {
        auto& ch = std::get<detail::SyncChannel<Event>>(channels_);
        if constexpr (sizeof...(Args) == 1 && (std::is_same_v<std::decay_t<Args>, Event> && ...))
            ch.publish_obj(std::forward<Args>(args)...);
        else
            ch.publish(std::forward<Args>(args)...);
    }

    template<typename T>
    void publish(T&& ev) noexcept {
        std::get<detail::SyncChannel<std::decay_t<T>>>(channels_).publish_obj(std::forward<T>(ev));
    }
};

} // namespace event_bus
