#pragma once

#include <functional>
#include "CallbackStorage.hpp"
#include "Common.hpp"
#include <type_traits>
#include <stdexcept>

// Synchronous Event Bus - publishes events immediately on the calling thread
// 
// Design decision: Direct invocation vs queue
// - We call subscribers immediately (synchronous) because it's simpler and more predictable
// - Pro: No queuing overhead, minimal latency
// - Pro: Easy to reason about - you know when callbacks have finished
// - Con: Publisher blocks until all callbacks complete (use AsyncEventBus if this is a problem)
template<typename EventType>
class SyncEventBus {
public:
    // Compile-time safety checks to catch errors early
    static_assert(std::is_copy_constructible_v<EventType>,
        "EventType must be copy constructible");
    static_assert(std::is_polymorphic_v<EventType>,
        "EventType must be polymorphic (have at least one virtual function)");

    using CallbackType = Callback<EventType>;
    using CallbackId = size_t;

    SyncEventBus() = default;
    ~SyncEventBus() = default;

    // Not copyable - event buses should be singletons or carefully managed
    SyncEventBus(const SyncEventBus&) = delete;
    SyncEventBus& operator=(const SyncEventBus&) = delete;

    // Movable - allows storing in containers or returning from functions
    SyncEventBus(SyncEventBus&&) noexcept = default;
    SyncEventBus& operator=(SyncEventBus&&) noexcept = default;

    // Subscribe to events with type filtering for derived event types
    template<typename DerivedEventType = EventType>
    CallbackId subscribe(Callback<DerivedEventType> callback) {
        static_assert(std::is_base_of_v<EventType, DerivedEventType>,
            "DerivedEventType must derive from EventType");
        
        // Runtime safety: prevent null callbacks which would crash later
        if (!callback) {
            throw std::invalid_argument("Cannot subscribe with null callback");
        }
        return storage_.template subscribe<DerivedEventType>(std::move(callback));
    }

    // Unsubscribe using callback ID
    bool unsubscribe(CallbackId id) {
        return storage_.unsubscribe(id);
    }

    // Publish an event to all subscribers
    void publish(const EventType& event) {
        storage_.invokeAll(event);
    }

    // Get number of subscribers
    size_t subscriberCount() const {
        return storage_.size();
    }

    // Check if there are any subscribers
    bool hasSubscribers() const {
        return !storage_.empty();
    }

    // Clear all subscriptions
    void clear() {
        storage_.clear();
    }

private:
    CallbackStorage<EventType> storage_;
};