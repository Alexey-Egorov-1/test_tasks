#pragma once

#include "base_event_bus.hpp"
namespace event_bus {

class SyncEventBus final : BaseEventBus {
public:
  template <typename EventType> void publish(const EventType &event) {
    base_publish(event);
  }
  template <typename EventType, typename F>
  Subscription::UniquePtr subscribe(F &&f) {
    return base_subscribe<EventType>(std::forward<F>(f));
  }
};
} // namespace event_bus