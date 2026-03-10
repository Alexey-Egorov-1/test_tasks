#pragma once

#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <typeindex>
#include <typeinfo>
#include "Common.hpp"

// Read-Copy-Update (RCU) pattern for lock-free reads
// 
// Design decision: We use RCU instead of a simple mutex because:
// - Pro: Event publishing (reads) never blocks, even during subscribe/unsubscribe
// - Pro: Multiple threads can publish events simultaneously without contention
// - Con: Subscribe/unsubscribe operations copy the entire callback list (slower writes)
// - Con: Uses more memory during modifications (two copies exist temporarily)
// 
// Trade-off rationale: In typical event bus usage, publish happens much more frequently
// than subscribe/unsubscribe, so optimizing reads is the right choice. The memory overhead
// is acceptable for most use cases since callback lists are usually small.
template<typename EventType>
class CallbackStorage {
public:
    using CallbackType = Callback<EventType>;
    using CallbackId = size_t;

    struct CallbackEntry {
        CallbackId id;
        CallbackType callback;

        CallbackEntry(CallbackId id, CallbackType cb)
            : id(id), callback(std::move(cb)) {
        }
    };

    struct Snapshot {
        std::vector<CallbackEntry> callbacks;
    };

    CallbackStorage() : nextId_(0) {
        // Initialize an empty snapshot
        snapshot_.store(std::make_shared<Snapshot>(), std::memory_order_release);
        
        // Compile-time safety: dynamic_cast only works with polymorphic types
        // This prevents subtle bugs where type filtering would silently fail
        static_assert(std::is_polymorphic_v<EventType>,
            "EventType must be polymorphic (have at least one virtual function)");
    }

    // Subscribe a callback and return its ID
    // This method is used internally for non-templated subscriptions (if needed)
    CallbackId subscribe(CallbackType callback) {
        return subscribe<EventType>(std::move(callback));
    }

    // Subscribe with type filtering for derived event types
    template<typename DerivedEventType>
    CallbackId subscribe(Callback<DerivedEventType> callback) {
        // Compile-time safety: ensure type relationships are correct before code even compiles
        static_assert(std::is_base_of_v<EventType, DerivedEventType>,
            "DerivedEventType must derive from EventType");

        std::lock_guard<std::mutex> lock(writeMutex_);  // blocks other writers

        CallbackId id = nextId_++;

        // Design decision: We wrap callbacks to perform runtime type filtering using dynamic_cast
        // - Pro: Subscribers only get events of the exact type they care about
        // - Pro: Type-safe - won't accidentally call callback with wrong event type
        // - Con: dynamic_cast has small runtime cost (but negligible compared to callback execution)
        // 
        // Alternative considered: type_index map lookup, but dynamic_cast is simpler and fast enough
        CallbackType wrappedCallback = [callback = std::move(callback)](const EventType& event) {
            // Runtime safety: dynamic_cast returns nullptr if event is not the right derived type
            if (const auto* derivedEvent = dynamic_cast<const DerivedEventType*>(&event)) {
                callback(*derivedEvent);
            }
            // If cast fails, callback is not invoked (type filtering)
        };

        // Copy-on-write: create new snapshot with added callback
        auto oldSnapshot = snapshot_.load(std::memory_order_acquire);
        auto newSnapshot = std::make_shared<Snapshot>(*oldSnapshot);
        newSnapshot->callbacks.emplace_back(id, std::move(wrappedCallback));

        // Atomically swap the snapshot pointer - this is the key to lock-free reads
        // Any thread currently reading the old snapshot keeps using it safely
        snapshot_.store(newSnapshot, std::memory_order_release);

        return id;
    }

    // Unsubscribe a callback by ID
    bool unsubscribe(CallbackId id) {
        std::lock_guard<std::mutex> lock(writeMutex_);

        auto oldSnapshot = snapshot_.load(std::memory_order_acquire);

        // Check if callback exists
        auto it = std::find_if(oldSnapshot->callbacks.begin(), oldSnapshot->callbacks.end(),
            [id](const CallbackEntry& entry) { return entry.id == id; });

        if (it == oldSnapshot->callbacks.end()) {
            return false;
        }

        // Copy-on-write: create new snapshot without the callback
        auto newSnapshot = std::make_shared<Snapshot>();
        newSnapshot->callbacks.reserve(oldSnapshot->callbacks.size() - 1);

        for (const auto& entry : oldSnapshot->callbacks) {
            if (entry.id != id) {
                newSnapshot->callbacks.push_back(entry);
            }
        }

        snapshot_.store(newSnapshot, std::memory_order_release);
        return true;
    }

    // Get current snapshot for iteration - useful to delete specific callback ids
    std::shared_ptr<const Snapshot> getSnapshot() const {
        return snapshot_.load(std::memory_order_acquire);
    }

    // Execute all callbacks with lock-free read
    // This is the hot path - gets called on every event publish
    void invokeAll(const EventType& event) const {
        // Key performance win: no locks needed here, just an atomic load
        // Multiple threads can call this simultaneously without any blocking
        auto currentSnapshot = snapshot_.load(std::memory_order_acquire);

        for (const auto& entry : currentSnapshot->callbacks) {
            entry.callback(event);
        }
    }

    // Get current number of callbacks
    size_t size() const {
        auto currentSnapshot = snapshot_.load(std::memory_order_acquire);
        return currentSnapshot->callbacks.size();
    }

    bool empty() const {
        auto currentSnapshot = snapshot_.load(std::memory_order_acquire);
        return currentSnapshot->callbacks.empty();
    }

    // Clear all callbacks
    void clear() {
        std::lock_guard<std::mutex> lock(writeMutex_);
        snapshot_.store(std::make_shared<Snapshot>(), std::memory_order_release);
    }

private:
    std::atomic<std::shared_ptr<Snapshot>> snapshot_;
    std::mutex writeMutex_;  // protects write operations (subscribe/unsubscribe)
    
    // Note: nextId_ could theoretically overflow after 2^64 subscriptions
    // but that's practically impossible and would take centuries even at millions of ops/sec
    // so we keep it simple without overflow checking
    std::atomic<CallbackId> nextId_;
};
