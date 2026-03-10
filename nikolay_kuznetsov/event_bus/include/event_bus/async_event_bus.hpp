#pragma once
#include <cstddef>
#include <functional>
#include <limits>
#include <mutex>
#include <queue>
#include <type_traits>
#include <utility>

#include "base_event_bus.hpp"
namespace event_bus {
class AsyncEventBus final : BaseEventBus {
public:
  AsyncEventBus() = default;

  template <typename EventType, typename F>
  Subscription::UniquePtr subscribe(F &&f) {
    return base_subscribe<EventType>(std::forward<F>(f));
  }

  template <typename EventType> void publish(EventType &&event) {
    using E = std::decay_t<EventType>;
    static_assert(
        std::is_copy_constructible_v<E> || std::is_move_constructible_v<E>,
        "Async publish<T>: T must be copyable or movable into the queue.");
    static_assert(std::is_move_assignable_v<E> || std::is_copy_assignable_v<E>,
                  "Async publish<T>: event must be assignable (often forbids "
                  "reference members).");

    std::function<void()> work_func(
        [this, p = std::forward<EventType>(event)]() { base_publish(p); });

    {
      std::lock_guard<std::mutex> lk(work_queue_mtx_);
      work_queue_.push(std::move(work_func));
    }
  }

  std::size_t
  dispatch(std::size_t max_events = std::numeric_limits<std::size_t>::max());

private:
  mutable std::mutex work_queue_mtx_; // [TODO] make thread-safe queue class
  std::queue<std::function<void()>> work_queue_;
};
} // namespace event_bus