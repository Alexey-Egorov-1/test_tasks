#pragma once

#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#include "subscription.hpp"
namespace event_bus {

class BaseEventBus {
public:
  template <typename EventType>
  using Callback = std::function<void(const EventType &)>;

protected:
  BaseEventBus() : subscriber_storage_(std::make_shared<SubscriberStorage>()) {}
  template <typename EventType, typename F>
  Subscription::UniquePtr base_subscribe(F &&f) {
    static_assert(std::is_invocable_r_v<void, F, const EventType &>,
                  "subscribe<T>(f): f must be callable as void(const T&).");

    BaseEventBus::Callback<EventType> typed = std::forward<F>(f);

    std::function<void(const void *)> erased =
        [typed = std::move(typed)](const void *p) {
          typed(*static_cast<const EventType *>(p));
        };

    const auto type_id = detail::GetTypeId<EventType>();
    const std::size_t sub_id =
        subscriber_storage_->add_subscription(type_id, std::move(erased));

    return std::make_unique<Subscription>(subscriber_storage_, type_id, sub_id);
  }

  template <typename EventType> void base_publish(const EventType &event) {
    const auto type_id = detail::GetTypeId<EventType>();

    auto snapshot = subscriber_storage_->snapshot(type_id);

    std::exception_ptr first_ep;
    for (auto &Subscriptionslot : snapshot) {
      try {
        Subscriptionslot.cb(static_cast<const void *>(&event));
      } catch (...) {
        if (!first_ep)
          first_ep = std::current_exception();
      }
    }
    if (first_ep)
      std::rethrow_exception(first_ep);
  }

  std::shared_ptr<SubscriberStorage> subscriber_storage_;
};
} // namespace event_bus