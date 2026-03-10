#include "event_bus/subscriber_storage.hpp"

namespace event_bus {

std::size_t
SubscriberStorage::add_subscription(std::type_index type_id,
                                    std::function<void(const void *)> cb) {
  if (!cb)
    throw std::invalid_argument("add_subscription(): empty callback");

  const std::size_t sub_id =
      next_sub_id_.fetch_add(1, std::memory_order_relaxed);

  {
    std::lock_guard<std::mutex> lk(mtx_);
    subs_[type_id].push_back(SubscriptionSlot{sub_id, std::move(cb)});
  }
  return sub_id;
}

void SubscriberStorage::remove_subscription(std::type_index type_id,
                                            std::size_t sub_id) noexcept {
  if (sub_id == 0)
    return;

  std::lock_guard<std::mutex> lk(mtx_);
  auto it = subs_.find(type_id);
  if (it == subs_.end())
    return;

  auto &v = it->second;
  for (std::size_t i = 0; i < v.size(); ++i) {
    if (v[i].sub_id == sub_id) {
      v[i] = std::move(v.back());
      v.pop_back();
      break;
    }
  }
  if (v.empty())
    subs_.erase(it);
}

std::vector<SubscriptionSlot>
SubscriberStorage::snapshot(std::type_index type_id) const {
  std::lock_guard<std::mutex> lk(mtx_);
  auto it = subs_.find(type_id);
  if (it == subs_.end())
    return {};
  return it->second;
}

} // namespace event_bus