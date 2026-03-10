#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <typeindex>

#include "subscription_handle.hpp"
#include "detail/callback_storage.hpp"


namespace event_bus {

class AsyncEventBus;


struct AsyncPrivateConstructorKey {
private:
    AsyncPrivateConstructorKey() = default;
    friend std::shared_ptr<AsyncEventBus> makeAsyncBus();
};

/*
  Asynchronous event bus implementation.

  Publishing an event is non-blocking - events are queued and processed in dispatch(). 
  This allows control over which thread executes the callbacks.

  Lifetime safety:
  - Use makeAsyncBus() factory function to create instances
  - SubscriptionHandles are safe even if bus is destroyed
  
  Threading model:
  - publish() can be called from any thread (non-blocking, thread-safe)
  - dispatch() processes queued events on the calling thread
  - callbacks execute on the thread that calls dispatch()
  - subscribe()/unsubscribe() are thread-safe

  Example: 
    auto pBus = makeAsyncBus();

    std::jthread dispatcher([pBus](std::stop_token token) {
        while (!token.stop_requested()) {
            pBus->dispatch();
            std::this_thread::sleep_for(10ms);
        }
    });

    // Other threads can publish
    pBus->publish(DataEvent{...});  // non-blocking
*/
class AsyncEventBus : public std::enable_shared_from_this<AsyncEventBus> {
public:

    explicit AsyncEventBus(AsyncPrivateConstructorKey) {}
    ~AsyncEventBus() = default;

    AsyncEventBus(const AsyncEventBus&) = delete;
    AsyncEventBus& operator=(const AsyncEventBus&) = delete;

    /*
      Non-movable: incompatible with enable_shared_from_this (requires stable address),
      contains non-movable std::mutex, and would invalidate active SubscriptionHandles.
      Instances are managed via shared_ptr (see makeAsyncBus()) - move the pointer, not the object.
    */
    AsyncEventBus(AsyncEventBus&&) = delete;
    AsyncEventBus& operator=(AsyncEventBus&&) = delete;

    /*
      Can be called from any thread.
      
      Returns RAII handle that unsubscribes on destruction, 
      so the handle must be stored to keep subscription alive.

      Example:
        auto handle = pBus->subscribe<NetworkEvent>([](const NetworkEvent& e) {
            update_ui(e.data);
        });
    */
    template<typename EventType>
    [[nodiscard]] SubscriptionHandle subscribe(
        std::function<void(const EventType&)> callback) {

        auto cbID = storage_.addCallback<EventType>(std::move(callback));

        // protect from dangling pointer on unsubscription
        auto weakThis = weak_from_this();

        auto unsubscribeFn = [weakThis, type = detail::typeIdOf<EventType>(), cbID]() {
            if (auto pBus = weakThis.lock())
                pBus->storage_.removeCallback(type, cbID);
        };

        return SubscriptionHandle(std::move(unsubscribeFn));
    }

    /*
      Non-blocking, can be called from any thread, returns immidiately.
      The event will be delivered to subscribers when dispatch() is called.
    */
    template<typename EventType>
    void publish(const EventType& event) {
        std::lock_guard lock(qMutex_);

        eventQ_.emplace_back([this, event]() {
            storage_.invokeCallbacksFor(event);
        });
    }

    /*
      Non-blocking, can be called from any thread.
      Dequeues all pending events and invokes their subscribers.
    */
    void dispatch() {
        decltype(eventQ_) events;
        {
            std::lock_guard lock(qMutex_);
            events = std::move(eventQ_);
            eventQ_.clear();
        }

        // process without holding the lock
        // (callbacks may publish new events or subscribe/unsubscribe)
        for (auto& f : events) 
            f();
    }
    
    
    [[nodiscard]] size_t eventQueueSize() const {
        std::lock_guard lock(qMutex_);
        return eventQ_.size();
    }

    
    template<typename EventType>
    [[nodiscard]] size_t subscriberCount() const {
        return storage_.subscriberCount<EventType>();
    }

private:
    detail::CallbackStorage storage_;

    mutable std::mutex qMutex_;
    std::deque<std::function<void()>> eventQ_;
};

}  // namespace event_bus
