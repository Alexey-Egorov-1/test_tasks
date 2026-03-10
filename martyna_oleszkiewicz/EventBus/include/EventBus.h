#ifndef EVENT_BUS_H
#define EVENT_BUS_H

#include "EventBusBase.h"
#include "Subscription.h"

class EventBus : public EventBusBase
{
public:
    template<typename Event>
    void publish(Event const& event);
};

template<typename Event>
void EventBus::publish(Event const& event)
{
    // create a copy of subscribers_ so mutex can be released before invoking callbacks
    std::vector<SubscriberEntry> eventSubs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subscribers_.find(typeid(Event));
        if (it != subscribers_.end())
        {
            eventSubs = it->second;
        }
    }

    for (auto& sub : eventSubs)
    {
        sub.callback(&event);
    }
}

#endif /* EVENT_BUS_H */
