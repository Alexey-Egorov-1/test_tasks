#pragma once

#include <algorithm>
#include <cassert>
#include <concepts>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

/// Synchronous event bus
///
/// - Allows subscribing to events of various types with callbacks.
/// - Callbacks are invoked synchronously when an event is published.
/// - The class is thread-safe and reentrant.
/// - RAII unsubscription via CallbackToken
///
///
/// Tradeoffs:
///
/// - CallbackToken and EventBus are friend classes. This is done to keep the public interface of both classes clean,
/// while allowing CallbackToken trigger unsubscription in its destructor. I considered making this communication via
/// a public method on EventBus, but that would allow end-users to call it directly with potentially invalid tokens.
/// Basically EventBus and CallbackToken is a single logical unit, so making them friends is acceptable.
///
/// - EventBus::subscribe requires explicit event type as a template parameter. At first I tried to deduce the event
/// type from the callback's first argument using type traits, but the implementation quickly became too complicated.
/// Furthermore it would not work with generic lambdas, so I had to keep both implementations anyway. Requiring
/// explicit event type makes usage a bit more verbose, but adds clarity.
///
/// - EventBus::publish makes a copy of event handler list. Pros: avoids deadlocks, allows reentrant subscriptions and
/// unsubscriptions. Cons: a callback might outlive its CallbackToken. Seems like we can't guarantee reentrancy,
/// deadlock safety and have strict lifetime management at the same time. As alternative, we could prohibit reentrant
/// subscriptions and unsubscriptions during event publishing, and check for that using a reentry guard.
///
/// - All EventBus::_callbacks are protected by a single shared_mutex. This is done to simplify the implementation. It
/// should not be a big deal as long as subscriptions/unsubscriptions are rare compared to event publishing. In case if
/// performance becomes an issue, more fine-grained locking should be implemented(i.e. separate mutex per event type).
/// Or multi-threaded usage might be disallowed altogether.
///
/// - EventBus::_unsubscribe requires linear search to find the callback to remove. Again, this is done to simplify the
/// implementation. As alternative, we could use std::list for storing callbacks and keep iterator in CallbackToken. But
/// I doubt that it's a good idea. Unsubscriptions should be rare compared to event publishing, so optimizing for that
/// case may have negative impact on overall performance.
///
/// - ICallbackStorage has no call virtual member function. Since when we trigger the callback, we know the exact event
/// type, we don't need to have a virtual call operator here. So instead of virtual call + cast, we have
/// cast + direct call.
///
/// - Invariants are checked using assert(). In case if implementation is correct, these checks should, obviously, never
/// fail. But if we're concerned about possible bugs and stability, we could replace assert-s with exceptions or if-s
/// with logging and early returns.
///
/// - dynamic_cast is used even though class invariants ensure that this cast always succeeds. We could use
/// assert(dynamic_cast) + static_cast instead, to catch possible bugs in debug and avoid runtime overhead in release.
/// But for simplicity, I chose to use dynamic_cast directly.
///
/// - No exception guarantees. I assumed that exceptions are rare and catastrophic. If not, then we need to
/// carefully decide what happens when exceptions are thrown from different parts of user's code(copy/move constructors,
/// destructors, callbacks) and implement appropriate exception handling and rollback mechanisms.

class EventBus;

namespace EventBusDetails {

template <class TEvent>
concept Event = requires {
    requires std::is_class_v<TEvent>;
};

template <class TCallback, class TEvent>
concept Callback = requires {
    requires std::invocable<TCallback, const TEvent&>;
    requires std::is_copy_constructible_v<TCallback> || std::is_move_constructible_v<TCallback>;
};

class ICallbackStorage {
public:
    virtual ~ICallbackStorage() noexcept = default;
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

    void call(const TEvent& event)
    {
        _callback(event);
    }

    const std::type_index& eventType() const override
    {
        return _eventType;
    }

private:
    inline static const std::type_index _eventType { typeid(TEvent) };

    std::move_only_function<void(const TEvent&)> _callback;
};

class CallbackToken {
public:
    explicit CallbackToken(EventBus& owner, std::weak_ptr<ICallbackStorage> storage);

    CallbackToken(const CallbackToken& other) = delete;
    CallbackToken& operator=(const CallbackToken& other) = delete;
    CallbackToken(CallbackToken&& other) noexcept;
    CallbackToken& operator=(CallbackToken&& other) noexcept;

    bool isValid() const;
    void detach();
    void reset();

    ~CallbackToken() noexcept;

private:
    EventBus* _owner = nullptr;
    std::weak_ptr<ICallbackStorage> _callbackStorage;

    friend class ::EventBus;
};

}

class EventBus {
public:
    using CallbackToken = EventBusDetails::CallbackToken;

    template <class TEvent, class TCallback>
        requires EventBusDetails::Event<TEvent> && EventBusDetails::Callback<TCallback, TEvent>
    [[nodiscard]] CallbackToken subscribe(TCallback&& callback)
    {
        using CallbackStorage = EventBusDetails::CallbackStorage<TEvent>;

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
        requires EventBusDetails::Event<TEvent>
    bool publish(const TEvent& event) const
    {
        using CallbackStorage = EventBusDetails::CallbackStorage<TEvent>;

        Callbacks callbacks = _copyCallbacks(typeid(TEvent));
        if (callbacks.empty()) {
            return false;
        }

        for (const std::shared_ptr<ICallbackStorage>& callbackStorage : callbacks) {
            CallbackStorage* specificCallbackStorage = dynamic_cast<CallbackStorage*>(callbackStorage.get());

            // INVARIANT: all callbacks in this list work with TEvent
            assert(specificCallbackStorage);

            specificCallbackStorage->call(event);
        }

        return true;
    }

private:
    using ICallbackStorage = EventBusDetails::ICallbackStorage;
    using Callbacks = std::vector<std::shared_ptr<ICallbackStorage>>;
    using CallbackMap = std::unordered_map<std::type_index, Callbacks>;

    void _unsubscribe(const CallbackToken& token);
    Callbacks _copyCallbacks(std::type_index eventType) const;

    CallbackMap _callbacks;
    mutable std::shared_mutex _callbacksMutex;

    friend class EventBusDetails::CallbackToken;
};
