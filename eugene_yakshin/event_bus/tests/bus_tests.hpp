#pragma once

#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>
#include <memory>
#include <optional>
#include <cassert>

#include "safe_cout.hpp"
#include "../include/event_bus/event_bus.hpp"


namespace event_bus::tests {

using namespace std;
using namespace std::chrono_literals;
    
struct BasicTestEvent {
    size_t value;
};

struct FileChangeEvent {
    string filename;
    string change_type;
};

struct MarketTradeEvent {
    string security_id;
    double price;
    int quantity;
};

struct LogEvent {
    string message;
    size_t severity;
};


inline void printThreadID(const std::string& msg) {
    safe_cout() << "[t " << std::this_thread::get_id() << "] " << msg << '\n';
}


void testSyncBus() {
    safe_cout() << "\n\nTest SyncEventBus basic functionality" << endl;

    auto pBus = event_bus::makeSyncBus();

    auto h1 = pBus->subscribe<FileChangeEvent>([](const FileChangeEvent& e) {
        printThreadID("FileChange callback");
        safe_cout() << "  File: " << e.filename << ", Type: " << e.change_type << '\n';
    });

    auto h2 = pBus->subscribe<MarketTradeEvent>([](const MarketTradeEvent& e) {
        printThreadID("Trade Logger");
        safe_cout() << "  Trade: " << e.security_id << " @ " << e.price
                  << " x" << e.quantity << '\n';
    });

    auto h3 = pBus->subscribe<MarketTradeEvent>([](const MarketTradeEvent& e) {
        printThreadID("Trade Analytics");
        safe_cout() << "  Analyzing trade volume: " << (e.price * e.quantity) << '\n';
    });

    printThreadID("Publishing FileChangeEvent");
    pBus->publish(FileChangeEvent{"config.txt", "modified"});

    printThreadID("Publishing MarketTradeEvent");
    pBus->publish(MarketTradeEvent{"AAPL", 150.25, 100});

    // RAII unsubscription
    {
        auto h4 = pBus->subscribe<FileChangeEvent>([](const FileChangeEvent& e) {
            safe_cout() << "  Temporary subscriber: " << e.filename << '\n';
        });

        safe_cout() << "\nSubscribers to FileChangeEvent: "
                  << pBus->subscriberCount<FileChangeEvent>() << '\n';
        pBus->publish(FileChangeEvent{"temp.txt", "created"});
    }

    safe_cout() << "After RAII unsubscribe: "
              << pBus->subscriberCount<FileChangeEvent>() << '\n';
    pBus->publish(FileChangeEvent{"final.txt", "deleted"});
}


void testAsyncBusThreaded() {
    safe_cout() << "\n\nTest AsyncEventBus with dispatcher thread" << endl;

    auto pBus = event_bus::makeAsyncBus();

    auto h1 = pBus->subscribe<LogEvent>([](const LogEvent& e) {
        printThreadID("LogEvent callback");
        safe_cout() << "  severity " << e.severity << " " << e.message << '\n';
    });

    jthread dispatcher([&pBus](stop_token token) {
        printThreadID("Dispatcher started");
        while (!token.stop_requested()) {
            pBus->dispatch();
            this_thread::sleep_for(10ms);
        }
        
        pBus->dispatch(); // Final dispatch to clear queue
        printThreadID("Dispatcher stopped");
    });

    jthread producer1([&pBus](stop_token token) {
        printThreadID("Producer 1 started");
        for (size_t i = 0; i < 3 && !token.stop_requested(); ++i) {
            pBus->publish(LogEvent{"Message from producer 1: " + to_string(i), 1});
            this_thread::sleep_for(15ms);
        }
    });

    jthread producer2([&pBus](stop_token token) {
        printThreadID("Producer 2 started");
        for (size_t i = 0; i < 3 && !token.stop_requested(); ++i) {
            pBus->publish(LogEvent{"Message from producer 2: " + to_string(i), 2});
            this_thread::sleep_for(20ms);
        }
    });

    this_thread::sleep_for(100ms);

    safe_cout() << "\nStopping threads..." << endl;
}


void testAsyncBusManual() {
    safe_cout() << "\n\nTest AsyncEventBus (Manual Dispatch)" << endl;

    auto pBus = event_bus::makeAsyncBus();

    auto h1 = pBus->subscribe<MarketTradeEvent>([](const MarketTradeEvent& e) {
        printThreadID("UI Update");
        safe_cout() << "  Updating chart: " << e.security_id << " -> $" << e.price << '\n';
    });

    // background publisher
    jthread market_feed([&pBus](stop_token token) {
        printThreadID("Market feed started");
        string symbols[] = {"AAPL", "GOOGL", "MSFT"};
        int idx = 0;

        while (!token.stop_requested()) {
            pBus->publish(MarketTradeEvent{
                symbols[idx % 3],
                100.0 + idx,
                (idx + 1) * 10
            });
            idx++;
            this_thread::sleep_for(25ms);
        }
    });

    // Main "GUI event loop" on main thread
    printThreadID("Main loop started");
    for (size_t frame = 0; frame < 5; ++frame) {
        safe_cout() << "\n--- Frame " << frame << " ---" << endl;
        this_thread::sleep_for(30ms);
        safe_cout() << "Events in queue: " << pBus->eventQueueSize() << '\n';
        pBus->dispatch();  // Callbacks execute on main thread
    }

    printThreadID("Main loop done");
}


void testExceptionHandling() {
    safe_cout() << "\n\nTest Exception Handling" << endl;

    auto pBus = event_bus::makeSyncBus();

    auto h1 = pBus->subscribe<LogEvent>([](const LogEvent& e) {
        safe_cout() << "Callback 1: " << e.message << '\n';
    });

    auto h2 = pBus->subscribe<LogEvent>([](const LogEvent&) {
        safe_cout() << "Callback 2: About to throw!" << '\n';
        throw runtime_error("Test exception");
    });

    auto h3 = pBus->subscribe<LogEvent>([](const LogEvent& e) {
        safe_cout() << "Callback 3: Still alive! " << e.message << '\n';
    });

    safe_cout() << "Publishing event (callback 2 will throw)..." << endl;
    pBus->publish(LogEvent{"Test message", 1});

    safe_cout() << "All callbacks executed despite exception!" << endl;
}


void testNodiscardWarning() {
    safe_cout() << "\n\nTest [[nodiscard]]" << endl;

    auto pBus = event_bus::makeSyncBus();

    // Uncomment to see compiler nodiscard warning:
    // pBus->subscribe<LogEvent>([](const LogEvent& e) {});

    [[maybe_unused]] auto h1 = pBus->subscribe<LogEvent>([](const LogEvent& e) {
        safe_cout() << "Proper subscription: " << e.message << '\n';
    });
    
    safe_cout() << "If you uncommented the line, you should see a compiler warning." << endl;
}


void testSyncBusDestroyedBeforeHandle() {
    safe_cout() << "\n\nTest SyncEventBus destroyed before SubscriptionHandle\n";

    optional<event_bus::SubscriptionHandle> handle;

    {
        auto pBus = event_bus::makeSyncBus();
        handle = pBus->subscribe<BasicTestEvent>([](const BasicTestEvent& e) {
            safe_cout() << "  Callback: " << e.value << '\n';
        });

        pBus->publish(BasicTestEvent{42});
        safe_cout() << "  Subscribers: " << pBus->subscriberCount<BasicTestEvent>() << '\n';

        // bus goes out of scope, gets destroyed
    }

    // handle is still alive, but bus is destroyed
    // Unsubscribe should be safe (no crash)
    safe_cout() << "  Bus destroyed, handle still alive\n";
    handle->unsubscribe();
    safe_cout() << "  Handle unsubscribed safely\n";
}


void testAsyncBusDestroyedBeforeHandle() {
    safe_cout() << "\n\nTest AsyncEventBus destroyed before SubscriptionHandle\n";

    optional<event_bus::SubscriptionHandle> handle;

    {
        auto pBus = event_bus::makeAsyncBus();
        handle = pBus->subscribe<BasicTestEvent>([](const BasicTestEvent& e) {
            safe_cout() << "  Callback: " << e.value << '\n';
        });

        pBus->publish(BasicTestEvent{99});
        pBus->dispatch();
        safe_cout() << "  Subscribers: " << pBus->subscriberCount<BasicTestEvent>() << '\n';

        // bus goes out of scope, gets destroyed
    }

    // handle is still alive, but bus is destroyed
    // Unsubscribe should be safe (no crash)
    safe_cout() << "  Bus destroyed, handle still alive\n";
    handle->unsubscribe();
    safe_cout() << "  Handle unsubscribed safely\n";
}


void testHandleDestroyedNormally() {
    safe_cout() << "\n\nTest Normal cleanup (handle destroyed first)\n";

    auto pBus = event_bus::makeSyncBus();

    {
        auto handle = pBus->subscribe<BasicTestEvent>([](const BasicTestEvent& e) {
            safe_cout() << "  Callback: " << e.value << '\n';
        });

        pBus->publish(BasicTestEvent{123});
        safe_cout() << "  Subscribers: " << pBus->subscriberCount<BasicTestEvent>() << '\n';

        // handle destroyed, unsubscribes
    }

    safe_cout() << "  Subscribers after handle destroyed: "
        << pBus->subscriberCount<BasicTestEvent>() << '\n';
    assert(pBus->subscriberCount<BasicTestEvent>() == 0);
}


void testSubscribeDuringCallback() {
    safe_cout() << "\n\nTest Subscribe/Unsubscribe during callback execution\n";
 
    auto pBus = event_bus::makeSyncBus();
    optional<event_bus::SubscriptionHandle> h2;
 
    auto h1 = pBus->subscribe<BasicTestEvent>([&](const BasicTestEvent& e) {
        printThreadID("Callback 1 executing");
        safe_cout() << "  Value: " << e.value << '\n';
 
        // Subscribe to new event during callback
        if (!h2) {
            safe_cout() << "  Subscribing to new callback during execution\n";
            h2 = pBus->subscribe<BasicTestEvent>([](const BasicTestEvent& e) {
                safe_cout() << "  New callback: " << e.value << '\n';
            });
        }
    });
 
    safe_cout() << "Initial subscribers: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
    pBus->publish(BasicTestEvent{42});
 
    safe_cout() << "Subscribers after first publish: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
    assert(pBus->subscriberCount<BasicTestEvent>() == 2);
 
    // Second publish should trigger both callbacks
    pBus->publish(BasicTestEvent{99});
}
 
 
void testPublishDuringCallback() {
    safe_cout() << "\n\nTest Publish event from within callback (reentrancy)\n";
 
    auto pBus = event_bus::makeSyncBus();
    size_t callback_count = 0;
    size_t max_depth = 3;
 
    auto h1 = pBus->subscribe<BasicTestEvent>([&](const BasicTestEvent& e) {
        callback_count++;
        printThreadID("Callback executing");
        safe_cout() << "  Depth: " << e.value << ", Total callbacks: " << callback_count << '\n';
 
        // Publish another event from within callback (reentrancy)
        if (e.value < max_depth) {
            safe_cout() << "  Publishing nested event from callback\n";
            pBus->publish(BasicTestEvent{e.value + 1});
        }
    });
 
    safe_cout() << "Publishing initial event (will trigger recursive publishes)\n";
    pBus->publish(BasicTestEvent{1});
 
    safe_cout() << "Total callbacks executed: " << callback_count << '\n';
    assert(callback_count == max_depth);
}
 
 
void testMoveOnlyEvent() {
    safe_cout() << "\n\nTest Move-only event types\n";
 
    struct MoveOnlyEvent {
        unique_ptr<string> data;
        size_t id;
 
        // Move-only: no copy constructor/assignment
        MoveOnlyEvent(const MoveOnlyEvent&) = delete;
        MoveOnlyEvent& operator=(const MoveOnlyEvent&) = delete;
 
        MoveOnlyEvent(unique_ptr<string> d, int i)
            : data(std::move(d)), id(i) {}
 
        MoveOnlyEvent(MoveOnlyEvent&&) = default;
        MoveOnlyEvent& operator=(MoveOnlyEvent&&) = default;
    };
 
    auto pBus = event_bus::makeSyncBus();
 
    auto h1 = pBus->subscribe<MoveOnlyEvent>([](const MoveOnlyEvent& e) {
        printThreadID("MoveOnlyEvent callback");
        safe_cout() << "  ID: " << e.id << ", Data: " << *e.data << '\n';
    });
 
    // Create and publish move-only event
    MoveOnlyEvent event(make_unique<string>("Important data"), 42);
    pBus->publish(event);  // publish takes const ref, so event stays valid
 
    safe_cout() << "  Event data still valid after publish: " << *event.data << '\n';
}
 
 
void testConcurrentStress() {
    safe_cout() << "\n\nTest Concurrent stress (subscribe/publish/unsubscribe)\n";
 
    auto pBus = event_bus::makeAsyncBus();
    atomic<size_t> total_events_received{0};
    atomic<size_t> total_events_published{0};
    constexpr size_t num_threads = 10;
    constexpr size_t ops_per_thread = 100;
 
    printThreadID("Starting concurrent stress test");
 
    // Subscriber threads: continuously subscribe/unsubscribe
    vector<jthread> subscriber_threads;
    for (size_t i = 0; i < num_threads / 2; ++i) {
        subscriber_threads.emplace_back([&, thread_id = i](stop_token token) {
            printThreadID("Subscriber thread " + to_string(thread_id) + " started");
 
            for (size_t j = 0; j < ops_per_thread && !token.stop_requested(); ++j) {
                auto h = pBus->subscribe<LogEvent>([&](const LogEvent&) {
                    total_events_received.fetch_add(1, memory_order_relaxed);
                });
 
                // Sometimes keep handle, sometimes unsubscribe immediately
                if (j % 3 == 0) {
                    this_thread::sleep_for(1ms);
                }
            }
        });
    }
 
    // Publisher threads: continuously publish
    vector<jthread> publisher_threads;
    for (size_t i = 0; i < num_threads / 2; ++i) {
        publisher_threads.emplace_back([&, thread_id = i](stop_token token) {
            printThreadID("Publisher thread " + to_string(thread_id) + " started");
 
            for (size_t j = 0; j < ops_per_thread && !token.stop_requested(); ++j) {
                pBus->publish(LogEvent{
                    "Thread " + to_string(thread_id) + " msg " + to_string(j),
                    thread_id
                });
                total_events_published.fetch_add(1, memory_order_relaxed);
            }
        });
    }
 
    // Dispatcher thread
    jthread dispatcher([&](stop_token token) {
        printThreadID("Dispatcher started");
        while (!token.stop_requested()) {
            pBus->dispatch();
            this_thread::sleep_for(5ms);
        }
        // Final dispatch to clear remaining events
        pBus->dispatch();
        printThreadID("Dispatcher stopped");
    });
 
    // Wait for all operations to complete
    this_thread::sleep_for(200ms);
 
    safe_cout() << "\nStopping all threads..." << endl;
    subscriber_threads.clear();
    publisher_threads.clear();
 
    // Final dispatch to process remaining events
    this_thread::sleep_for(50ms);
    pBus->dispatch();
 
    safe_cout() << "Total events published: " << total_events_published.load() << '\n';
    safe_cout() << "Total events received: " << total_events_received.load() << '\n';
    safe_cout() << "Final queued events: " << pBus->eventQueueSize() << '\n';
}
 
 
void testMultipleUnsubscribe() {
    safe_cout() << "\n\nTest Multiple unsubscribe calls (idempotence)\n";
 
    auto pBus = event_bus::makeSyncBus();
 
    auto handle = pBus->subscribe<BasicTestEvent>([](const BasicTestEvent& e) {
        safe_cout() << "  Callback: " << e.value << '\n';
    });
 
    safe_cout() << "Subscribers: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
    assert(pBus->subscriberCount<BasicTestEvent>() == 1);
 
    // First unsubscribe
    handle.unsubscribe();
    safe_cout() << "After first unsubscribe: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
    assert(pBus->subscriberCount<BasicTestEvent>() == 0);
 
    // Second unsubscribe (should be safe)
    handle.unsubscribe();
    safe_cout() << "After second unsubscribe: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
    assert(pBus->subscriberCount<BasicTestEvent>() == 0);
 
    // Third unsubscribe (still safe)
    handle.unsubscribe();
    safe_cout() << "After third unsubscribe: " << pBus->subscriberCount<BasicTestEvent>() << '\n';
 
    safe_cout() << "Multiple unsubscribe calls handled safely\n";
}
    
}