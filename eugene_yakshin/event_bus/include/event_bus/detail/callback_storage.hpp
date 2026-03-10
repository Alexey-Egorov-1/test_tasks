#pragma once

#include <algorithm>
#include <any>
#include <flat_map>
#include <functional>
#include <mutex>
#include <typeindex>
#include <vector>


namespace event_bus::detail {

using TypeId = std::type_index;

template<typename EventType>
inline TypeId typeIdOf() noexcept { return typeid(EventType); }

/*
  Thread-safe storage for type-erased callbacks.
  Internally uses std::type_index to map event types to subscribers.
  Callbacks are stored as std::any and cast back to the correct type when invoked.
  
  For the sake of simplicity, I decided to not add real logging functionality. 
*/

class CallbackStorage {
public:
    using CallbackId = size_t;

    template<typename EventType>
    CallbackId addCallback(std::function<void(const EventType&)> callback) {
        
        const auto typeID = typeIdOf<EventType>();
        CallbackEntry entry;
        entry.callback = std::any(std::move(callback));
        
        // a thing to keep in mind: nextID_ could be atomic, 
        // however each atomic operation invalidates caches on all processor cores, 
        // so it is important to understand the usage scenarios and context.
        // I choose a simpler option with a small enough critical section.
        
        std::lock_guard lock(mutex_);
        CallbackId id = ++nextID_;
        entry.id = id;
        subscribers_[typeID].emplace_back(std::move(entry));

        return id;
    }

    
    // Mutex operations can throw std::system_error (rare), 
    // which is caught by the caller.
    void removeCallback(TypeId typeID, CallbackId cbID) {
        std::lock_guard lock(mutex_);

        auto it = subscribers_.find(typeID);
        if (it == subscribers_.end())
            return;

        auto& callbacks = it->second;
        callbacks.erase(
            std::remove_if(callbacks.begin(), callbacks.end(),
                [cbID](const CallbackEntry& e) { return e.id == cbID; }),
            callbacks.end()
        );

        // Trade-off: erasing empty entries saves memory and speeds up invokeCallbacksFor() 
        // (early return if no subscribers), but causes reallocation if the same event type 
        // is re-subscribed later. For high subscribe/unsubscribe frequency, keeping empty 
        // entries may be faster.
        if (callbacks.empty()) 
            subscribers_.erase(it);
    }

    
    // If a callback throws, others still execute. 
    // Exceptions are silently ignored, but could be logged.
    template<typename EventType>
    void invokeCallbacksFor(const EventType& eventType) {
        // copy callbacks to avoid holding lock during invocation
        thread_local std::vector<std::any> callbacksCopy;
        callbacksCopy.clear();
        {
            std::lock_guard lock(mutex_);

            auto it = subscribers_.find(typeIdOf<EventType>());
            if (it == subscribers_.end())
                return; 

            auto& eventSubscribers = it->second;
            callbacksCopy.reserve(eventSubscribers.size()); // allocations happen, 
                                                            // but rarer and rarer as we go 
            for (const auto& entry : eventSubscribers) 
                callbacksCopy.emplace_back(entry.callback);
        }

        for (auto& f : callbacksCopy) {
            try {
                auto& cb = std::any_cast<std::function<void(const EventType&)>&>(f);
                cb(eventType);
            } catch (const std::exception& e) {
                // std::cerr << "Exception in callback: " << e.what() << '\n';
            } catch (...) {}
        }
    }


    template<typename EventType>
    size_t subscriberCount() const {
        std::lock_guard lock(mutex_);

        auto it = subscribers_.find(typeIdOf<EventType>());
        if (it == subscribers_.end())
            return 0;

        return it->second.size();
    }

private:
    struct CallbackEntry {
        CallbackId id;
        std::any callback;  // std::function<void(const EventType&)>
    };

    mutable std::mutex mutex_;
    
    // std::flat_map has better cache locality and performance with small number of event types.
    // For ~50 event types, read-heavy,
    // flat_map O(log N) search + sequential memory outperforms
    // unordered_map O(1) hash + indirect memory access.
    // Trade-off: slower insert/erase (O(N) vs O(1)), but those are cold paths.
    // Custom allocators without a proven necessity is an overengineering 
    // and a premature optimization.
    // Boost::container::flat_map is good, but adds dependency and not necessarily better than std::flat_map.
    // Optionally, we could add reserve() methods or ctor params to reduce reallocations, if needed.
    std::flat_map<TypeId, std::vector<CallbackEntry>> subscribers_;
    
    CallbackId nextID_ {0};
};

}  // namespace event_bus::detail
