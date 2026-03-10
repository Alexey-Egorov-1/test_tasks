#include <iostream>
#include <thread>
#include <chrono>
#include "SyncEventBus.hpp"
#include "AsyncEventBus.hpp"
#include "Events.hpp"

void testSyncEventBus() {
    std::cout << "=== Testing Synchronous Event Bus ===" << std::endl;

    SyncEventBus<Event> syncBus;

    // Subscribe multiple listeners
    auto id1 = syncBus.subscribe<NumberEvent>([](const NumberEvent& event) {
        std::cout << "Number Subscriber 1 received: " << event.value << std::endl;
        });

    syncBus.subscribe<MessageEvent>([](const MessageEvent& event) {
        std::cout << "Message Subscriber received: " << event.message << std::endl;
        });

    std::cout << "Subscriber count: " << syncBus.subscriberCount() << std::endl;

    // Publish events
    syncBus.publish(NumberEvent(42));
    syncBus.publish(NumberEvent(100));
    syncBus.publish(MessageEvent("Hello"));

    // Unsubscribe one
    syncBus.unsubscribe(id1);
    std::cout << "\nAfter unsubscribing Number subscriber: " << std::endl;
    syncBus.publish(NumberEvent(200));

    std::cout << std::endl;
}

void testAsyncEventBus() {
    std::cout << "=== Testing Asynchronous Event Bus ===" << std::endl;

    AsyncEventBus<Event> asyncBus;

    asyncBus.subscribe<MessageEvent>([](const MessageEvent& event) {
        std::cout << "Async Message subscriber: " << event.message << std::endl;
        });

    asyncBus.subscribe<NumberEvent>([](const NumberEvent& event) {
        std::cout << "Async Number subscriber: " << event.value << std::endl;
        });

    // Publish events (non-blocking)
    asyncBus.publish(MessageEvent("Hello"));
    asyncBus.publish(NumberEvent(1));
    asyncBus.publish(MessageEvent("World"));
    asyncBus.publish(NumberEvent(2));
    asyncBus.publish(MessageEvent("Async"));
    asyncBus.publish(NumberEvent(3));

    std::cout << "Published 3 events, pending: " << asyncBus.pendingEvents() << std::endl;
    std::cout << "Main thread continues immediately..." << std::endl;

    // Dispatch on current thread
    asyncBus.dispatch();

    std::cout << "After dispatch, pending: " << asyncBus.pendingEvents() << std::endl;
    std::cout << std::endl;
}

int main() {
    try {
        testSyncEventBus();
        testAsyncEventBus();
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}