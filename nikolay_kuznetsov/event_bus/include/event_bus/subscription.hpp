#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <typeindex>
#include <utility>

#include "subscriber_storage.hpp"
namespace event_bus {

class Subscription final {
public:
  using UniquePtr = std::unique_ptr<Subscription>;

  Subscription(const Subscription &) = delete;
  Subscription &operator=(const Subscription &) = delete;
  Subscription(Subscription &&) = delete;
  Subscription &operator=(Subscription &&) = delete;

  ~Subscription() { unsubscribe(); }

  void unsubscribe() noexcept;

  inline explicit operator bool() const noexcept {
    return sub_id_.load(std::memory_order_relaxed) != 0 &&
           !subscriber_storage_.expired();
  }

  Subscription(std::weak_ptr<SubscriberStorage> subscriber_storage,
               std::type_index type_id, std::size_t sub_id)
      : subscriber_storage_(std::move(subscriber_storage)), type_id_(type_id),
        sub_id_(sub_id) {}

private:
  std::weak_ptr<SubscriberStorage> subscriber_storage_;
  std::type_index type_id_;
  std::atomic_size_t sub_id_{0};
};
} // namespace event_bus