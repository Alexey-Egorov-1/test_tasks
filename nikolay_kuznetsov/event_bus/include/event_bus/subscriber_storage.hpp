#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>
namespace detail {

template <typename T> std::type_index GetTypeId() {
  return std::type_index(typeid(T));
}
} // namespace detail
namespace event_bus {

struct SubscriptionSlot final {
  std::size_t sub_id;
  std::function<void(const void *)> cb;
};
class SubscriberStorage final {
public:
  SubscriberStorage() = default;

  std::size_t add_subscription(std::type_index type_id,
                               std::function<void(const void *)> cb);

  void remove_subscription(std::type_index type_id,
                           std::size_t sub_id) noexcept;
  std::vector<SubscriptionSlot> snapshot(std::type_index type_id) const;

private:
  mutable std::mutex mtx_;
  std::unordered_map<std::type_index, std::vector<SubscriptionSlot>> subs_;
  std::atomic_size_t next_sub_id_{1};
};
} // namespace event_bus