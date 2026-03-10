#pragma once

#include <thread>
#include <queue>
#include <mutex>
#include <memory>
#include <functional>
#include "CallbackStorage.hpp"
#include "Common.hpp"
#include <type_traits>
#include <stdexcept>

// Asynchronous Event Bus - queues events for later dispatch
// 
// Design decision: Manual dispatch vs automatic background thread
// - We use manual dispatch() instead of an automatic worker thread because it's simpler
// - Pro: No thread management complexity, no shutdown coordination needed
// - Pro: Caller controls when/where events are processed (useful for single-threaded contexts)
// - Pro: No race conditions between destructor and worker thread
// - Con: Requires explicit dispatch() calls (but this gives more control)
// 
// Note: Event queue is thread-safe, so multiple threads can publish() concurrently
template<typename EventType>
class AsyncEventBus {
public:
    // Compile-time safety checks
    static_assert(std::is_copy_constructible_v<EventType>,
        "EventType must be copy constructible");
    static_assert(std::is_polymorphic_v<EventType>,
        "EventType must be polymorphic (have at least one virtual function)");

    using CallbackType = Callback<EventType>;
    using CallbackId = size_t;

    AsyncEventBus() = default;

    ~AsyncEventBus() = default;

    // Not copyable - same rationale as SyncEventBus
    AsyncEventBus(const AsyncEventBus&) = delete;
    AsyncEventBus& operator=(const AsyncEventBus&) = delete;

    // Movable - allows flexibility in usage
    AsyncEventBus(AsyncEventBus&&) noexcept = default;
    AsyncEventBus& operator=(AsyncEventBus&&) noexcept = default;

    // Subscribe to events with type filtering for derived event types
    template<typename DerivedEventType = EventType>
    CallbackId subscribe(Callback<DerivedEventType> callback) {
        static_assert(std::is_base_of_v<EventType, DerivedEventType>,
            "DerivedEventType must derive from EventType");
        
        // Runtime safety: catch null callbacks early with clear error message
        if (!callback) {
            throw std::invalid_argument("Cannot subscribe with null callback");
        }
        return storage_.template subscribe<DerivedEventType>(std::move(callback));
    }

    // Unsubscribe using callback ID
    bool unsubscribe(CallbackId id) {
        return storage_.unsubscribe(id);
    }

    // Publish an event (non-blocking, adds to queue)
    // Template parameter allows capturing the actual derived type
    template<typename DerivedEventType = EventType>
    void publish(const DerivedEventType& event) {
        static_assert(std::is_base_of_v<EventType, DerivedEventType>,
            "DerivedEventType must derive from EventType");
        
        std::lock_guard<std::mutex> lock(queueMutex_);
        
        // Design decision: We store events in shared_ptr and use lambda wrapper
        // - Pro: Preserves the actual derived type of the event (not just base class)
        // - Pro: shared_ptr handles lifetime management automatically
        // - Con: Extra heap allocation per event (but negligible for most use cases)
        // 
        // Alternative considered: Copying events directly, but that would slice derived types
        auto eventPtr = std::make_shared<DerivedEventType>(event);
        eventQueue_.push([eventPtr]() -> const EventType& {
            return *eventPtr;
        });
    }

    // Dispatch all currently queued events on current thread
    void dispatch() {
        std::queue<std::function<const EventType&()>> eventsToProcess;

        // Design decision: We swap the queue instead of locking during processing
        // - Pro: Minimizes lock time - only held during the swap, not during event processing
        // - Pro: New events can be published while we're processing old ones
        // - Con: Events published during dispatch() won't be processed until next dispatch()
        //        (but this is actually good - prevents infinite loops if callbacks publish events)
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            std::swap(eventsToProcess, eventQueue_);
        }

        // Process all events outside the lock - this is safe because we own eventsToProcess
        while (!eventsToProcess.empty()) {
            const EventType& event = eventsToProcess.front()();
            storage_.invokeAll(event);
            eventsToProcess.pop();
        }
    }

    // Get number of subscribers
    size_t subscriberCount() const {
        return storage_.size();
    }

    // Check if there are any subscribers
    bool hasSubscribers() const {
        return !storage_.empty();
    }

    // Get number of pending events in queue
    size_t pendingEvents() const {
        std::lock_guard<std::mutex> lock(queueMutex_);
        return eventQueue_.size();
    }

    // Clear all subscriptions
    void clear() {
        storage_.clear();
    }

    // Clear pending events in queue
    void clearQueue() {
        std::lock_guard<std::mutex> lock(queueMutex_);
        std::queue<std::function<const EventType&()>> empty;
        std::swap(eventQueue_, empty);
    }

private:
    CallbackStorage<EventType> storage_;

    // Note: eventQueue_ is unbounded - could grow indefinitely if publish() is called
    // faster than dispatch(). This keeps the design simple. If bounded queue is needed,
    // consider adding a max size check in publish() (but that adds complexity)
    std::queue<std::function<const EventType&()>> eventQueue_;
    mutable std::mutex queueMutex_;
};