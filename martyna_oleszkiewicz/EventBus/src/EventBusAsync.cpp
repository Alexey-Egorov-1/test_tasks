#include "EventBusAsync.h"

void EventBusAsync::dispatch()
{
    // create a copy of queue_ so mutex can be released before processing the queue
    std::queue<QueuedEvent> eventQueue;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // clear the queue_ by swapping it with an empty one
        std::swap(eventQueue, queue_);
    }

    while (!eventQueue.empty())
    {
        auto const& queuedEvent = eventQueue.front();
        auto it                 = subscribers_.find(queuedEvent.type);
        if (it != subscribers_.end())
        {
            for (auto& sub : it->second)
            {
                sub.callback(queuedEvent.event.get());
            }
        }
        // remove the processed event
        eventQueue.pop();
    }
}