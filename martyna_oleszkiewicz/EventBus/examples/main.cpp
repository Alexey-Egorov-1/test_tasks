#include "EventBus.h"
#include "EventBusAsync.h"

#include <iostream>

struct EventA
{
    int id_a;
};

struct EventB
{
    std::string id_b;
};

int main(int argc, char const* argv[])
{
    // SYNCHRONOUS EVENTBUS
    EventBus eb;

    Subscription subA = eb.subscribe<EventA>(
        [](EventA const& e)
        { std::cout << "SYNC: Event A occured with id: " << e.id_a << std::endl; });
    eb.publish(EventB{}); // EventB is not subscribed yet
    {
        Subscription subB = eb.subscribe<EventB>(
            [](EventB const& e)
            { std::cout << "SYNC: Event B occured with id: " << e.id_b << std::endl; });
        eb.publish(EventB{"Hello world!"});
        // subB lifetime ends here
    }
    eb.publish(EventB{"EventB subscriber was destroyed"});
    eb.publish(EventA{1});

    // ASYNCHRONOUS EVENTBUS
    EventBusAsync ebAsync;

    Subscription subAsyncA = ebAsync.subscribe<EventA>(
        [](EventA const& e)
        { std::cout << "ASYNC: Event A occured with id: " << e.id_a << std::endl; });
    Subscription subAsyncB = ebAsync.subscribe<EventB>(
        [](EventB const& e)
        { std::cout << "ASYNC: Event B occured with id: " << e.id_b << std::endl; });
    ebAsync.publish(EventB{"Hello async world!"});
    ebAsync.publish(EventA{2});
    std::cout << "Async events queued..." << std::endl;
    ebAsync.dispatch();

    return 0;
}

// Expected output of demo executable:
// SYNC: Event B occured with id: Hello world!
// SYNC: Event A occured with id: 1
// Async events queued...
// ASYNC: Event B occured with id: Hello async world!
// ASYNC: Event A occured with id: 2