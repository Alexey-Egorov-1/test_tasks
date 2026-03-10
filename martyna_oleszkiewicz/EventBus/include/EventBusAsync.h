#ifndef EVENT_BUS_ASYNC_H
#define EVENT_BUS_ASYNC_H

#include "EventBusBase.h"
#include "Subscription.h"

#include <memory>
#include <queue>

class EventBusAsync : public EventBusBase
{
private:
    struct QueuedEvent
    {
        std::type_index type;
        std::shared_ptr<void> event;
    };

    std::queue<QueuedEvent> queue_;

public:
    template<typename Event>
    void publish(Event const& event);
    void dispatch();
};

template<typename Event>
void EventBusAsync::publish(Event const& event)
{
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push({typeid(Event), std::make_shared<Event>(event)});
}

#endif /* EVENT_BUS_ASYNC_H */
