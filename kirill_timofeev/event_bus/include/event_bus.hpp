/**
 * @file event_bus.hpp
 * @brief A type-safe publisher-subscriber event bus library
 *
 * Design Goals:
 * - Compile-time type safety via concepts
 * - Hard to misuse: RAII handles prevent dangling subscriptions
 * - Exception safety: Bad callbacks don't break the bus
 * - Clear ownership: Explicit thread semantics for async operations
 */

#ifndef EVENT_BUS_HPP
#define EVENT_BUS_HPP

#include <functional>
#include <mutex>
#include <shared_mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>
#include <any>
#include <atomic>
#include <queue>
#include <condition_variable>
#include <thread>
#include <stdexcept>
#include <utility>
#include <concepts>
#include <exception>
#include <type_traits>

namespace event_bus {

/**
 * @brief Constraint for valid event types
 *
 * Events must be:
 * - A class/struct type (not primitives - enforces intentional event design)
 * - Copy constructible (for storage in std::any)
 * - Not a reference or pointer (enforces value semantics)
 */
template<typename T>
concept Event = std::is_class_v<T>
             && std::copy_constructible<T>
             && !std::is_reference_v<T>
             && !std::is_pointer_v<T>;

/**
 * @brief Constraint for valid callback types
 *
 * Callbacks must be invocable with const EventT& and return void
 */
template<typename F, typename EventT>
concept EventCallback = Event<EventT>
                     && std::invocable<F, const EventT&>
                     && std::same_as<std::invoke_result_t<F, const EventT&>, void>;

// =============================================================================
// Forward declarations
// =============================================================================

class SyncEventBus;
class AsyncEventBus;

namespace detail {

// -----------------------------------------------------------------------------
// SubscriptionId: Unique identifier for each subscription
// -----------------------------------------------------------------------------
using SubscriptionId = std::uint64_t;

inline SubscriptionId generate_subscription_id() noexcept {
    static std::atomic<SubscriptionId> counter{0};
    return ++counter;
}

// -----------------------------------------------------------------------------
// TypeErasedCallback: Wraps typed callback in type-erased container
// -----------------------------------------------------------------------------
class TypeErasedCallback {
public:
    TypeErasedCallback() = default;  // Default constructor for vector resize

    template<Event EventT>
    explicit TypeErasedCallback(std::function<void(const EventT&)> callback)
        : callback_(std::move(callback))
        , invoker_([](const std::any& cb, const std::any& event) {
            std::invoke(
                std::any_cast<const std::function<void(const EventT&)>&>(cb),
                std::any_cast<const EventT&>(event)
            );
        })
    {}

    void invoke(const std::any& event) const {
        invoker_(callback_, event);
    }

private:
    std::any callback_;
    std::function<void(const std::any&, const std::any&)> invoker_;
};

// -----------------------------------------------------------------------------
// SubscriptionEntry: Pairs callback with its unique ID
// -----------------------------------------------------------------------------
struct SubscriptionEntry {
    SubscriptionId id;
    std::shared_ptr<TypeErasedCallback> callback;  // Shared ownership for fast snapshot
};

// -----------------------------------------------------------------------------
// EventQueue: Thread-safe queue for async event delivery
// -----------------------------------------------------------------------------
class EventQueue {
public:
    struct QueuedEvent {
        std::type_index type{typeid(void)};
        std::any event;
    };

    void push(std::type_index type, std::any event) {
        {
            std::lock_guard lock(mutex_);
            queue_.push({type, std::move(event)});
        }
        cv_.notify_one();
    }

    /**
     * @brief Blocking wait for event - suspends thread until event available
     * @return true if event retrieved, false if stopped and empty
     *
     * This BLOCKS the calling thread (via condition_variable::wait) until:
     * 1. An event is available → returns true, populates 'out'
     * 2. Queue is stopped AND empty → returns false
     *
     * Use case: Dedicated consumer thread that should sleep when idle
     */
    [[nodiscard]] bool wait_pop(QueuedEvent& out) {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this] { return !queue_.empty() || stopped_; });

        if (queue_.empty()) {
            return false;  // Stopped and empty
        }

        out = std::move(queue_.front());
        queue_.pop();
        return true;
    }

    /**
     * @brief Non-waiting check and pop - returns immediately
     * @return true if event retrieved, false if queue was empty
     *
     * The mutex is held briefly (~nanoseconds) for thread-safe access only.
     * This does NOT suspend the thread waiting for events.
     *
     * Use case: Game loop / polling style where caller controls timing
     */
    [[nodiscard]] bool try_pop(QueuedEvent& out) {
        std::lock_guard lock(mutex_);
        if (queue_.empty()) {
            return false;
        }
        out = std::move(queue_.front());
        queue_.pop();
        return true;
    }

    void stop() noexcept {
        {
            std::lock_guard lock(mutex_);
            stopped_ = true;
        }
        cv_.notify_all();
    }

    [[nodiscard]] bool is_stopped() const noexcept {
        std::lock_guard lock(mutex_);
        return stopped_;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<QueuedEvent> queue_;
    bool stopped_ = false;
};

} // namespace detail

// =============================================================================
// ScopedSubscription: RAII handle for subscription lifetime management
// =============================================================================
/**
 * @brief RAII wrapper that automatically unsubscribes when destroyed
 *
 * This handle MUST be stored. If discarded, the subscription is immediately
 * cancelled. This is intentional - better no subscription than a dangling one.
 */
class [[nodiscard("Subscription cancelled immediately if not stored")]]
ScopedSubscription {
public:
    ScopedSubscription() = default;

    ScopedSubscription(detail::SubscriptionId id,
                       std::type_index type,
                       std::function<void(detail::SubscriptionId, std::type_index)> unsubscribe_fn)
        : id_(id)
        , type_(type)
        , unsubscribe_fn_(std::move(unsubscribe_fn))
        , active_(true)
    {}

    // Move-only semantics
    ScopedSubscription(const ScopedSubscription&) = delete;
    ScopedSubscription& operator=(const ScopedSubscription&) = delete;

    ScopedSubscription(ScopedSubscription&& other) noexcept
        : id_(other.id_)
        , type_(other.type_)
        , unsubscribe_fn_(std::move(other.unsubscribe_fn_))
        , active_(std::exchange(other.active_, false))
    {}

    ScopedSubscription& operator=(ScopedSubscription&& other) noexcept {
        if (this != &other) {
            unsubscribe();
            id_ = other.id_;
            type_ = other.type_;
            unsubscribe_fn_ = std::move(other.unsubscribe_fn_);
            active_ = std::exchange(other.active_, false);
        }
        return *this;
    }

    ~ScopedSubscription() {
        unsubscribe();
    }

    void unsubscribe() noexcept {
        if (active_ && unsubscribe_fn_) {
            try {
                unsubscribe_fn_(id_, type_);
            } catch (...) {
                // Suppress - destructor must not throw
            }
            active_ = false;
        }
    }

    [[nodiscard]] bool is_active() const noexcept { return active_; }
    [[nodiscard]] detail::SubscriptionId id() const noexcept { return id_; }

private:
    detail::SubscriptionId id_ = 0;
    std::type_index type_ = typeid(void);
    std::function<void(detail::SubscriptionId, std::type_index)> unsubscribe_fn_;
    bool active_ = false;
};

// =============================================================================
// SyncEventBus: Synchronous event delivery
// =============================================================================
/**
 * @brief Event bus with synchronous (blocking) event delivery
 *
 * publish() blocks until all subscriber callbacks complete.
 *
 * Thread Safety:
 * - Multiple threads can publish concurrently (shared lock)
 * - Subscribe/unsubscribe requires exclusive access
 */
class SyncEventBus {
public:
    SyncEventBus() = default;

    // Non-copyable, non-movable (subscribers reference this)
    SyncEventBus(const SyncEventBus&) = delete;
    SyncEventBus& operator=(const SyncEventBus&) = delete;
    SyncEventBus(SyncEventBus&&) = delete;
    SyncEventBus& operator=(SyncEventBus&&) = delete;

    /**
     * @brief Subscribe to events of type EventT
     *
     * @tparam EventT Event type (must satisfy Event concept)
     * @tparam F Callback type (must satisfy EventCallback<F, EventT>)
     * @return ScopedSubscription - MUST be stored or subscription is cancelled
     *
     * Compile-time enforced:
     * - EventT must be a copyable class type
     * - Callback must accept const EventT& and return void
     */
    template<Event EventT, EventCallback<EventT> F>
    [[nodiscard]] ScopedSubscription subscribe(F&& callback) {
        std::function<void(const EventT&)> func{std::forward<F>(callback)};

        if (!func) {
            throw std::invalid_argument("Callback cannot be null");
        }

        auto id = detail::generate_subscription_id();
        auto type = std::type_index(typeid(EventT));

        {
            std::unique_lock lock(mutex_);
            subscribers_[type].emplace_back(id, std::make_shared<detail::TypeErasedCallback>(std::move(func)));
        }

        return ScopedSubscription(
            id, type,
            [this](detail::SubscriptionId sub_id, std::type_index sub_type) {
                do_unsubscribe(sub_id, sub_type);
            }
        );
    }

    /**
     * @brief Publish an event to all subscribers (blocking)
     *
     * Executes all callbacks before returning. If any throws,
     * remaining callbacks still execute, then first exception is rethrown.
     */
    template<Event EventT>
    void publish(const EventT& event) {
        auto type = std::type_index(typeid(EventT));
        std::any boxed_event = event;

        // Thread-local snapshot of shared_ptrs (fast to copy, safe from races)
        thread_local std::vector<std::shared_ptr<detail::TypeErasedCallback>> snapshot;

        std::size_t count = 0;
        {
            std::shared_lock lock(mutex_);
            if (auto it = subscribers_.find(type); it != subscribers_.end()) {
                const auto& callbacks = it->second;
                snapshot.resize(callbacks.size());  // Resize to fit, reuses existing elements
                for (const auto& entry : callbacks) {
                    snapshot[count++] = entry.callback;  // Assignment reuses memory
                }
            }
        }

        // Execute callbacks without lock (allows reentrant subscribe)
        std::exception_ptr first_exception;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& callback = snapshot[i];
            try {
                callback->invoke(boxed_event);
            } catch (...) {
                if (!first_exception) {
                    first_exception = std::current_exception();
                }
            }
        }

        if (first_exception) {
            std::rethrow_exception(first_exception);
        }
    }

    template<Event EventT>
    [[nodiscard]] std::size_t subscriber_count() const noexcept {
        auto type = std::type_index(typeid(EventT));
        std::shared_lock lock(mutex_);
        if (auto it = subscribers_.find(type); it != subscribers_.end()) {
            return it->second.size();
        }
        return 0;
    }

private:
    void do_unsubscribe(detail::SubscriptionId id, std::type_index type) {
        std::unique_lock lock(mutex_);
        if (auto it = subscribers_.find(type); it != subscribers_.end()) {
            std::erase_if(it->second, [id](const auto& entry) { return entry.id == id; });
        }
    }

    mutable std::shared_mutex mutex_;
    std::unordered_map<std::type_index, std::vector<detail::SubscriptionEntry>> subscribers_;
};

// =============================================================================
// AsyncEventBus: Asynchronous event delivery with explicit dispatch
// =============================================================================
/**
 * @brief Event bus with asynchronous (non-blocking) publishing
 *
 * Events are queued on publish(), executed when dispatch() is called.
 *
 * Threading Model:
 * - publish(): Any thread, returns immediately (just queues)
 * - dispatch(): Callbacks run on the CALLING thread (explicit control)
 */
class AsyncEventBus {
public:
    AsyncEventBus() = default;

    ~AsyncEventBus() {
        shutdown();
    }

    // Non-copyable, non-movable
    AsyncEventBus(const AsyncEventBus&) = delete;
    AsyncEventBus& operator=(const AsyncEventBus&) = delete;
    AsyncEventBus(AsyncEventBus&&) = delete;
    AsyncEventBus& operator=(AsyncEventBus&&) = delete;

    template<Event EventT, EventCallback<EventT> F>
    [[nodiscard]] ScopedSubscription subscribe(F&& callback) {
        std::function<void(const EventT&)> func{std::forward<F>(callback)};

        if (!func) {
            throw std::invalid_argument("Callback cannot be null");
        }

        auto id = detail::generate_subscription_id();
        auto type = std::type_index(typeid(EventT));

        {
            std::unique_lock lock(mutex_);
            subscribers_[type].emplace_back(id, std::make_shared<detail::TypeErasedCallback>(std::move(func)));
        }

        return ScopedSubscription(
            id, type,
            [this](detail::SubscriptionId sub_id, std::type_index sub_type) {
                do_unsubscribe(sub_id, sub_type);
            }
        );
    }

    /**
     * @brief Queue an event for later dispatch
     * @throws std::runtime_error if bus is shut down
     *
     * Returns immediately - does not execute callbacks.
     */
    template<Event EventT>
    void publish(const EventT& event) {
        if (shutdown_.load(std::memory_order_acquire)) {
            throw std::runtime_error("Cannot publish to shut down AsyncEventBus");
        }
        queue_.push(std::type_index(typeid(EventT)), std::any(event));
    }

    /**
     * @brief Wait for and dispatch one event (BLOCKING)
     *
     * Suspends calling thread until event available, then executes
     * all matching callbacks ON THIS THREAD.
     *
     * @return true if event dispatched, false if shutdown and queue empty
     *
     * Use case: Dedicated consumer thread
     * @code
     * std::jthread consumer([&bus](std::stop_token st) {
     *     while (!st.stop_requested() && bus.dispatch()) { }
     * });
     * @endcode
     */
    bool dispatch() {
        detail::EventQueue::QueuedEvent queued;
        if (!queue_.wait_pop(queued)) {
            return false;
        }
        dispatch_event(queued.type, queued.event);
        return true;
    }

    /**
     * @brief Try to dispatch one event (NON-BLOCKING)
     *
     * Returns immediately if no event queued.
     *
     * @return true if event dispatched, false if queue empty
     *
     * Use case: Game loop / polling
     * @code
     * while (running) {
     *     bus.try_dispatch();  // Process if available
     *     do_other_work();
     * }
     * @endcode
     */
    bool try_dispatch() {
        detail::EventQueue::QueuedEvent queued;
        if (!queue_.try_pop(queued)) {
            return false;
        }
        dispatch_event(queued.type, queued.event);
        return true;
    }

    /**
     * @brief Dispatch all queued events (non-blocking drain)
     * @return Number of events dispatched
     */
    std::size_t dispatch_all() {
        std::size_t count = 0;
        while (try_dispatch()) {
            ++count;
        }
        return count;
    }

    /**
     * @brief Signal shutdown - unblocks waiting dispatch() calls
     *
     * After shutdown:
     * - publish() throws std::runtime_error
     * - dispatch() returns false once queue drains
     */
    void shutdown() noexcept {
        shutdown_.store(true, std::memory_order_release);
        queue_.stop();
    }

    [[nodiscard]] bool is_shutdown() const noexcept {
        return shutdown_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::size_t queue_size() const noexcept {
        return queue_.size();
    }

    template<Event EventT>
    [[nodiscard]] std::size_t subscriber_count() const noexcept {
        auto type = std::type_index(typeid(EventT));
        std::shared_lock lock(mutex_);
        if (auto it = subscribers_.find(type); it != subscribers_.end()) {
            return it->second.size();
        }
        return 0;
    }

private:
    void do_unsubscribe(detail::SubscriptionId id, std::type_index type) {
        std::unique_lock lock(mutex_);
        if (auto it = subscribers_.find(type); it != subscribers_.end()) {
            std::erase_if(it->second, [id](const auto& entry) { return entry.id == id; });
        }
    }

    void dispatch_event(std::type_index type, const std::any& event) {
        // Thread-local snapshot of shared_ptrs (fast to copy, safe from races)
        thread_local std::vector<std::shared_ptr<detail::TypeErasedCallback>> snapshot;

        std::size_t count = 0;
        {
            std::shared_lock lock(mutex_);
            if (auto it = subscribers_.find(type); it != subscribers_.end()) {
                const auto& callbacks = it->second;
                snapshot.resize(callbacks.size());  // Resize to fit, reuses existing elements
                for (const auto& entry : callbacks) {
                    snapshot[count++] = entry.callback;  // Assignment reuses memory
                }
            }
        }

        // Execute callbacks without lock
        std::exception_ptr first_exception;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& callback = snapshot[i];
            try {
                callback->invoke(event);
            } catch (...) {
                if (!first_exception) {
                    first_exception = std::current_exception();
                }
            }
        }

        if (first_exception) {
            std::rethrow_exception(first_exception);
        }
    }

    mutable std::shared_mutex mutex_;
    std::unordered_map<std::type_index, std::vector<detail::SubscriptionEntry>> subscribers_;
    detail::EventQueue queue_;
    std::atomic<bool> shutdown_{false};
};

} // namespace event_bus

#endif // EVENT_BUS_HPP