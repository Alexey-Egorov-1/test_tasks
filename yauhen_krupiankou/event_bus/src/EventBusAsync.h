#pragma once

#include <atomic>
#include <cassert>
#include <concepts>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stop_token>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <vector>

/// Asynchronous event bus
///
/// - Allows subscribing to events of various types with callbacks.
/// - Callbacks are invoked asynchronously when dispatch() is called.
/// - The class is thread-safe and reentrant.
/// - RAII unsubscription via CallbackToken
///
///
/// Tradeoffs:
///
/// - This class reimplenents part of EventBus functionality. I considered implementing EventBusAsync on top of
/// EventBus, but they both have way too many tiny differences that add unnecessary constraints and overhead.
/// Implementing EventBusAsync separately gives more freedom in choosing the right data structures and algorithms.
///
///- EventBusAsync::dispatch locks _callbacksMutex twice: first for removing stale callbacks, and then for finding
/// callbacks for the events being dispatched. We could have one unique_lock for both operations, but considering that
/// unsubscriptions are rare compared to event publishing, most of the time we don't need exclusive access to
/// _callbacks.
///
/// - EventBusAsync::_removeStaleCallbacks iterates over all registered callbacks. This is done to simplify the
/// implementation. As alternative, we could keep a separate list of stale callbacks to remove
///
/// - IEventStorage is a handmade std::any replacement that supports move-only types. If we know beforehand that all
/// events will be copyable, we could use std::any instead.
///
/// - EventBusAsync::_events is protected by a single std::mutex. This is done to simplify the implementation. But this
/// might be inefficient since publish is expected to be called frequently. As alternative, we could use a lock-free
/// queue, or at least keep separate queues per event type to reduce contention.
///
/// Same tradeoffs as in EventBus with the same reasons and alternatives:
///
/// - CallbackToken and EventBusAsync are friend classes
/// - EventBusAsync::subscribe requires explicit event type as a template parameter
/// - All EventBusAsync::_callbacks are protected by a single shared_mutex
/// - Invariants are checked using assert()
/// - dynamic_cast is used even though class invariants ensure that this cast always succeeds
/// - No exception guarantees
/// - EventBusAsync::dispatch makes a copy of event handler list

class EventBusAsync;

namespace EventBusAsyncDetails {

template <class TEvent>
concept Event = requires {
    requires std::is_class_v<std::remove_cvref_t<TEvent>>;
    requires std::constructible_from<std::remove_cvref_t<TEvent>, TEvent>;
};

template <class TCallback, class TEvent>
concept Callback = requires {
    requires std::invocable<TCallback, const TEvent&>;
    requires std::is_copy_constructible_v<TCallback> || std::is_move_constructible_v<TCallback>;
};

class IEventStorage {
public:
    virtual const std::type_index& eventType() const = 0;
    virtual ~IEventStorage() noexcept = default;
};

template <class TEvent>
    requires Event<TEvent>
class EventStorage final : public IEventStorage {
public:
    template <class TEventFwd>
        requires std::constructible_from<TEvent, TEventFwd>
    explicit EventStorage(TEventFwd&& event)
        : _event(std::forward<TEventFwd>(event))
    {
    }

    const std::type_index& eventType() const override
    {
        return _eventType;
    }

    const TEvent& event() const
    {
        return _event;
    }

private:
    TEvent _event;
    inline static const std::type_index _eventType { typeid(TEvent) };
};

class ICallbackStorage {
public:
    virtual ~ICallbackStorage() noexcept = default;
    virtual void call(const IEventStorage& eventStorage) = 0;
    virtual void deleteLater() = 0;
    virtual bool isMarkedForDeletion() const = 0;
    virtual const std::type_index& eventType() const = 0;
};

template <class TEvent>
    requires Event<TEvent>
class CallbackStorage final : public ICallbackStorage {
public:
    template <class TCallback>
        requires Callback<TCallback, TEvent>
    explicit CallbackStorage(TCallback&& callback)
        : _callback(std::forward<TCallback>(callback))
    {
    }

    void call(const IEventStorage& eventStorage) override
    {
        // INVARIANT: event is TEvent
        assert(eventStorage.eventType() == _eventType);

        const EventStorage<TEvent>* specificEventStorage = dynamic_cast<const EventStorage<TEvent>*>(&eventStorage);

        // INVARIANT: event storage is EventStorage<TEvent>
        assert(specificEventStorage);

        _callback(specificEventStorage->event());
    }

    void deleteLater() override
    {
        _markedForDeletion.test_and_set();
    }

    bool isMarkedForDeletion() const override
    {
        return _markedForDeletion.test();
    }

    const std::type_index& eventType() const override
    {
        return _eventType;
    }

private:
    std::move_only_function<void(const TEvent&)> _callback;
    std::atomic_flag _markedForDeletion;
    inline static const std::type_index _eventType { typeid(TEvent) };
};

class CallbackToken {
public:
    explicit CallbackToken(EventBusAsync& owner, std::weak_ptr<ICallbackStorage> storage);

    CallbackToken(const CallbackToken& other) = delete;
    CallbackToken& operator=(const CallbackToken& other) = delete;
    CallbackToken(CallbackToken&& other) noexcept;
    CallbackToken& operator=(CallbackToken&& other) noexcept;

    bool isValid() const;
    void detach();
    void reset();

    ~CallbackToken() noexcept;

private:
    EventBusAsync* _owner = nullptr;
    std::weak_ptr<ICallbackStorage> _callbackStorage;

    friend class ::EventBusAsync;
};
}

class EventBusAsync {
public:
    using CallbackToken = EventBusAsyncDetails::CallbackToken;

    template <class TEvent, class TCallback>
        requires EventBusAsyncDetails::Event<TEvent> && EventBusAsyncDetails::Callback<TCallback, TEvent>
    [[nodiscard]] CallbackToken subscribe(TCallback&& callback)
    {
        using CallbackStorage = EventBusAsyncDetails::CallbackStorage<TEvent>;

        std::shared_ptr<CallbackStorage> callbackStorage
            = std::make_shared<CallbackStorage>(std::forward<TCallback>(callback));

        CallbackToken token { *this, callbackStorage };

        {
            const std::unique_lock<std::shared_mutex> lock { _callbacksMutex };

            Callbacks& eventCallbacks = _callbacks[callbackStorage->eventType()];
            eventCallbacks.push_back(std::move(callbackStorage));
        }

        return token;
    }

    template <class TEvent>
        requires EventBusAsyncDetails::Event<TEvent>
    void publish(TEvent&& event)
    {
        using EventStorage = EventBusAsyncDetails::EventStorage<std::remove_cvref_t<TEvent>>;

        std::unique_ptr<EventStorage> eventStorage = std::make_unique<EventStorage>(std::forward<TEvent>(event));

        {
            const std::scoped_lock<std::mutex> lock { _eventsMutex };
            _events.push_back(std::move(eventStorage));
        }
    }

    void dispatch(std::stop_token stopToken);

private:
    using ICallbackStorage = EventBusAsyncDetails::ICallbackStorage;
    using Callbacks = std::vector<std::shared_ptr<ICallbackStorage>>;
    using CallbackMap = std::unordered_map<std::type_index, Callbacks>;

    using IEventStorage = EventBusAsyncDetails::IEventStorage;
    using Events = std::vector<std::unique_ptr<IEventStorage>>;

    void _unsubscribe(const CallbackToken& token);
    void _removeStaleCallbacks();
    CallbackMap _findCallbacks(const Events& events) const;
    Events _takeEvents();
    void _restoreTakenEvents(Events::iterator begin, Events::iterator end);

    Events _events;
    mutable std::mutex _eventsMutex;

    CallbackMap _callbacks;
    mutable std::shared_mutex _callbacksMutex;

    std::atomic_bool _hasStaleCallbacks { false };

    friend class EventBusAsyncDetails::CallbackToken;
};
