#include "event_bus/subscription.hpp"

void event_bus::Subscription::unsubscribe() noexcept {
  auto subscriber_storage = subscriber_storage_.lock();
  if (!subscriber_storage)
    return;
  const std::size_t sid = sub_id_.exchange(0, std::memory_order_relaxed);
  if (sid == 0)
    return;
  subscriber_storage->remove_subscription(type_id_, sid);
}