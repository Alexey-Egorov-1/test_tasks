#pragma once

#include <any>
#include <concepts>
#include <functional>
#include <mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>

// Design favors simplicity, reliability and ease of use.
//
// Type Safety
// Template-based API with type-safe callbacks. Uses `std::type_index` for runtime dispatch.
// Events don't need to be polymorphic - any type works.
//
// Performance
// Every publish might allocate memory (std::any).
// This keeps the implementation simple but might not suit high-frequency event loops.
//
// Single mutex protects the subscriber map, so subscribing blocks publishing and vice versa even for different event types.
// Good enough for most cases, but can cause contention in highly concurrent scenarios.
//
// Move Semantics
// Events can be moved when publishing to avoid copying large objects. Callbacks receive `const EventType&` to the same object.
//
// Memory Management
// No unsubscribe - callbacks live until the EventBus is destroyed. Keeps the API simple but means you can't release resources early.
// Code can be extended with subscription handlers if needed.
//
// Unbounded queue (AsyncEventBus) - if you publish faster than you dispatch, the queue might grow without limit.
// But any large short-term burst will be correctly processed.
//
// Error Handling
// Exceptions in callbacks are caught and silently suppressed. One bad callback won't crash others,
// but you also won't know it failed. Can be solved with customizable exception handler (may default to crash).
//
// AsyncEventBus Behavior
// Destructor doesn't drain the queue - you need to call dispatch() explicitly before destroying the bus,
// or undispatched events are lost. This prevents blocking on destruction but makes it easy to forget.


namespace event_bus {

class SyncEventBus {
   public:
    SyncEventBus() = default;

    ~SyncEventBus() = default;

    // Non-copyable
    SyncEventBus(const SyncEventBus&) = delete;

    SyncEventBus& operator=(const SyncEventBus&) = delete;

    // Non-movable
    SyncEventBus(SyncEventBus&&) = delete;

    SyncEventBus& operator=(SyncEventBus&&) = delete;

    // Subscribe to events of type EventType
    template<typename EventType, typename Callable>
        requires std::invocable<Callable, const EventType&>
    void subscribe(Callable&& callback) {
        const auto type_idx = std::type_index(typeid(EventType));
        std::lock_guard lock(mutex_);

        subscribers_[type_idx].emplace_back([callback = std::forward<Callable>(callback)](const std::any& event) {
            try {
                callback(std::any_cast<const EventType&>(event));
            } catch (...) {
            }
        });
    }

    // Publish an event (blocks until all callbacks complete)
    template<typename EventType>
    void publish(EventType&& event) {
        const auto type_idx = std::type_index(typeid(EventType));

        std::vector<std::function<void(const std::any&)>> callbacks;
        {
            std::lock_guard lock(mutex_);
            if (const auto it = subscribers_.find(type_idx); it != subscribers_.end()) {
                callbacks = it->second;
            }
        }

        auto event_data = std::make_any<EventType>(std::forward<EventType>(event));
        for (const auto& callback : callbacks) {
            callback(event_data);
        }
    }

   private:
    std::mutex mutex_;
    std::unordered_map<std::type_index, std::vector<std::function<void(const std::any&)>>> subscribers_;
};

class AsyncEventBus {
   public:
    AsyncEventBus() = default;

    ~AsyncEventBus() = default;

    // Non-copyable
    AsyncEventBus(const AsyncEventBus&) = delete;

    AsyncEventBus& operator=(const AsyncEventBus&) = delete;

    // Non-movable
    AsyncEventBus(AsyncEventBus&&) = delete;

    AsyncEventBus& operator=(AsyncEventBus&&) = delete;

    // Subscribe to events of type EventType
    template<typename EventType, typename Callable>
        requires std::invocable<Callable, const EventType&>
    void subscribe(Callable&& callback) {
        const auto type_idx = std::type_index(typeid(EventType));
        std::lock_guard lock(subscribers_mutex_);

        subscribers_[type_idx].emplace_back([callback = std::forward<Callable>(callback)](const std::any& event) {
            try {
                callback(std::any_cast<const EventType&>(event));
            } catch (...) {
            }
        });
    }

    // Publish an event (returns immediately, event queued for dispatch)
    template<typename EventType>
    void publish(EventType&& event) {
        std::lock_guard lock(queue_mutex_);
        event_queue_.push_back(std::make_any<EventType>(std::forward<EventType>(event)));
    }

    // Process all queued events
    void dispatch() {
        std::vector<std::any> local_queue;
        {
            std::lock_guard lock(queue_mutex_);
            std::swap(local_queue, event_queue_);
        }

        for (const auto& event : local_queue) {
            const auto type_idx = std::type_index(event.type());

            std::vector<std::function<void(const std::any&)>> callbacks;
            {
                std::lock_guard lock(subscribers_mutex_);
                if (const auto it = subscribers_.find(type_idx); it != subscribers_.end()) {
                    callbacks = it->second;
                }
            }

            for (const auto& callback : callbacks) {
                callback(event);
            }
        }
    }

   private:

    std::unordered_map<std::type_index, std::vector<std::function<void(const std::any&)>>> subscribers_;
    std::mutex subscribers_mutex_;

    std::vector<std::any> event_queue_;
    std::mutex queue_mutex_;
};
}  // namespace event_bus