#ifndef EVENT_BUS_BASE_H
#define EVENT_BUS_BASE_H

#include "Subscription.h"

#include <functional>
#include <mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>

class EventBusBase
{
protected:
    struct SubscriberEntry
    {
        size_t id;
        std::function<void(void const*)> callback;
    };

    std::unordered_map<std::type_index, std::vector<SubscriberEntry>> subscribers_;
    size_t nextId_{0}; // id for setting SubscriberEntry
    std::mutex mutex_; // mutex used to protect subscribers_ from a potential data race when using
                       // multiple threads

public:
    template<typename Event>
    Subscription subscribe(std::function<void(Event const&)> callback)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        size_t id       = nextId_++;
        auto& eventSubs = subscribers_[typeid(Event)]; // create entry if it doesn't exist yet
        // converting to type-erased callback to allow storing callbacks of different types in one
        // vector
        eventSubs.push_back(
            {id,
             // capture callback by move, to avoid dangling references, as the vector will outlive
             // the callback variable
             [c = std::move(callback)](void const* event)
             {
                 // cast to the correct event type
                 c(*static_cast<Event const*>(event));
             }});

        // return an object which will automatically unsubscribe when the subscriber lifetime is
        // over
        return Subscription(
            [this, id]()
            {
                auto it = subscribers_.find(typeid(Event));
                if (it != subscribers_.end())
                {
                    auto& subsVec = it->second;
                    subsVec.erase(
                        std::remove_if(
                            subsVec.begin(),
                            subsVec.end(),
                            [id](SubscriberEntry const& s) { return s.id == id; }),
                        subsVec.end());
                }
            });
    }
};

#endif /* EVENT_BUS_BASE_H */
