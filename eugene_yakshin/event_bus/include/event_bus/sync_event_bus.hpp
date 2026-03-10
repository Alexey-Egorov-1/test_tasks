#pragma once

#include <functional>
#include <memory>
#include <typeindex>

#include "subscription_handle.hpp"
#include "detail/callback_storage.hpp"


namespace event_bus {

class SyncEventBus;


struct SyncPrivateConstructorKey {
private:
    SyncPrivateConstructorKey() = default;
    friend std::shared_ptr<SyncEventBus> makeSyncBus();
};

/*
  Synchronous event bus implementation.

  Publishing an event blocks until all subscriber callbacks finish executing.
  Callbacks are executed on the thread that calls publish().

  Lifetime safety:
  - Use makeSyncBus() factory function to create instances
  - SubscriptionHandles are safe even if bus is destroyed

  Thread-safety:
  - subscribe(), unsubscribe(), publish() are thread-safe
  - Multiple threads can publish different events concurrently

  Example:
    auto pBus = makeSyncBus();

    auto handle = pBus->subscribe<FileChangeEvent>([](const auto& e) {
        std::cout << "File changed: " << e.filename << '\n';
    });

    pBus->publish(FileChangeEvent{"test.txt"});  // blocks until callback completes
*/
class SyncEventBus : public std::enable_shared_from_this<SyncEventBus> {
public:

    explicit SyncEventBus(SyncPrivateConstructorKey) {}
    ~SyncEventBus() = default;

    SyncEventBus(const SyncEventBus&) = delete;
    SyncEventBus& operator=(const SyncEventBus&) = delete;

    /*
     Non-movable: incompatible with enable_shared_from_this (requires stable address),
     contains non-movable std::mutex, and would invalidate active SubscriptionHandles.
     Instances are managed via shared_ptr (see makeSyncBus()) - move the pointer, not the object.
    */
    SyncEventBus(SyncEventBus&&) = delete;
    SyncEventBus& operator=(SyncEventBus&&) = delete;

    /*
      Returns RAII handle that unsubscribes on destruction, 
      so the handle must be stored to keep subscription alive.

      Example:
        auto handle = pBus->subscribe<MyEvent>([](const MyEvent& e) {
            // handle event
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
     Blocks until all callbacks complete. 
     Callbacks are executed sequentially on the calling thread. 
     If a callback throws, the exception is caught, others still execute.
    
     Not using const EventType&& because events are plain data 
     and will anyway be copied on invoke.
     Also, const EventType& prevents from use after move mistakes at call sites
    */
    template<typename EventType>
    void publish(const EventType& event) {
        storage_.invokeCallbacksFor(event);
    }


    template<typename EventType>
    [[nodiscard]] size_t subscriberCount() const {
        return storage_.subscriberCount<EventType>();
    }

private:
    detail::CallbackStorage storage_;
};

}  // namespace event_bus
