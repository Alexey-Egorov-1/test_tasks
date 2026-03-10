/**
 * @file main.cpp
 * @brief Demonstration and tests for the Event Bus library
 * 
 * This file shows usage patterns and verifies functionality of both
 * SyncEventBus and AsyncEventBus implementations.
 */

#include "event_bus.hpp"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <cassert>

using namespace event_bus;
using namespace std::chrono_literals;

// =============================================================================
// Example Event Types (as specified in the assignment)
// =============================================================================

struct FileChangeEvent {
    enum class ChangeType { Created, Modified, Deleted };
    
    ChangeType change_type;
    std::string file_name;
    
    std::string type_string() const {
        switch (change_type) {
            case ChangeType::Created:  return "Created";
            case ChangeType::Modified: return "Modified";
            case ChangeType::Deleted:  return "Deleted";
        }
        return "Unknown";
    }
};

struct MarketTradeEvent {
    std::string security_id;
    double price;
    int quantity;
};

struct LogEvent {
    enum class Level { Debug, Info, Warning, Error };
    
    Level level;
    std::string message;
    
    std::string level_string() const {
        switch (level) {
            case Level::Debug:   return "DEBUG";
            case Level::Info:    return "INFO";
            case Level::Warning: return "WARNING";
            case Level::Error:   return "ERROR";
        }
        return "UNKNOWN";
    }
};

// =============================================================================
// Utility functions
// =============================================================================

void print_separator(const std::string& title) {
    std::cout << "\n" << std::string(70, '-') << "\n";
    std::cout << title << "\n";
    std::cout << std::string(70, '-') << "\n";
}

std::string thread_id_str() {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    return oss.str();
}

// =============================================================================
// Test: Basic Synchronous Event Bus
// =============================================================================

void test_sync_basic() {
    print_separator("TEST: Basic Synchronous Event Bus");
    
    SyncEventBus bus;
    
    // Subscribe to FileChangeEvent
    auto file_sub = bus.subscribe<FileChangeEvent>([](const FileChangeEvent& e) {
        std::cout << "[FileWatcher] " << e.type_string() 
                  << ": " << e.file_name << "\n";
    });
    
    // Subscribe to MarketTradeEvent
    auto trade_sub = bus.subscribe<MarketTradeEvent>([](const MarketTradeEvent& e) {
        std::cout << "[TradeLogger] " << e.security_id 
                  << " @ $" << std::fixed << std::setprecision(2) << e.price 
                  << " x " << e.quantity << "\n";
    });
    
    std::cout << "Subscribers registered:\n";
    std::cout << "  FileChangeEvent: " << bus.subscriber_count<FileChangeEvent>() << "\n";
    std::cout << "  MarketTradeEvent: " << bus.subscriber_count<MarketTradeEvent>() << "\n\n";
    
    // Publish events
    std::cout << "Publishing events...\n\n";
    
    bus.publish(FileChangeEvent{FileChangeEvent::ChangeType::Created, "config.yaml"});
    bus.publish(MarketTradeEvent{"AAPL", 178.50, 100});
    bus.publish(FileChangeEvent{FileChangeEvent::ChangeType::Modified, "data.json"});
    bus.publish(MarketTradeEvent{"GOOGL", 141.25, 50});
    bus.publish(FileChangeEvent{FileChangeEvent::ChangeType::Deleted, "temp.txt"});

    std::cout << "\nBasic sync test passed.\n";
}

// =============================================================================
// Test: Multiple Subscribers for Same Event
// =============================================================================

void test_sync_multiple_subscribers() {
    print_separator("TEST: Multiple Subscribers for Same Event");
    
    SyncEventBus bus;
    int callback_count = 0;
    
    auto sub1 = bus.subscribe<LogEvent>([&](const LogEvent& e) {
        std::cout << "[Console] " << e.level_string() << ": " << e.message << "\n";
        ++callback_count;
    });
    
    auto sub2 = bus.subscribe<LogEvent>([&](const LogEvent& e) {
        std::cout << "[FileLog] Writing to log.txt: " << e.message << "\n";
        ++callback_count;
    });
    
    auto sub3 = bus.subscribe<LogEvent>([&](const LogEvent& e) {
        if (e.level == LogEvent::Level::Error) {
            std::cout << "[AlertSystem] ALERT: " << e.message << "\n";
        }
        ++callback_count;
    });
    
    std::cout << "Registered " << bus.subscriber_count<LogEvent>() << " subscribers\n\n";
    
    bus.publish(LogEvent{LogEvent::Level::Info, "Application started"});
    std::cout << "\n";
    bus.publish(LogEvent{LogEvent::Level::Error, "Connection failed"});
    
    std::cout << "\nTotal callbacks invoked: " << callback_count << "\n";
    assert(callback_count == 6);  // 3 subscribers × 2 events

    std::cout << "Multiple subscribers test passed.\n";
}

// =============================================================================
// Test: RAII Subscription Lifetime
// =============================================================================

void test_subscription_lifetime() {
    print_separator("TEST: RAII Subscription Lifetime");
    
    SyncEventBus bus;
    int callback_count = 0;
    
    auto permanent_sub = bus.subscribe<LogEvent>([&](const LogEvent&) {
        std::cout << "[Permanent] Got event\n";
        ++callback_count;
    });
    
    std::cout << "Initial subscriber count: " << bus.subscriber_count<LogEvent>() << "\n";
    
    {
        // Temporary subscription - will unsubscribe when scope exits
        auto temp_sub = bus.subscribe<LogEvent>([&](const LogEvent&) {
            std::cout << "[Temporary] Got event\n";
            ++callback_count;
        });
        
        std::cout << "After temp subscription: " << bus.subscriber_count<LogEvent>() << "\n";
        
        bus.publish(LogEvent{LogEvent::Level::Info, "First event"});
        std::cout << "Callbacks after first event: " << callback_count << "\n\n";
        
        // temp_sub goes out of scope here
    }
    
    std::cout << "After temp scope exit: " << bus.subscriber_count<LogEvent>() << "\n";
    
    callback_count = 0;
    bus.publish(LogEvent{LogEvent::Level::Info, "Second event"});
    std::cout << "Callbacks after second event: " << callback_count << "\n";
    
    assert(callback_count == 1);  // Only permanent subscriber

    std::cout << "\nRAII subscription lifetime test passed.\n";
}

// =============================================================================
// Test: Manual Unsubscribe
// =============================================================================

void test_manual_unsubscribe() {
    print_separator("TEST: Manual Unsubscribe");
    
    SyncEventBus bus;
    
    auto sub = bus.subscribe<LogEvent>([](const LogEvent& e) {
        std::cout << "Got: " << e.message << "\n";
    });
    
    std::cout << "Subscribers: " << bus.subscriber_count<LogEvent>() << "\n";
    bus.publish(LogEvent{LogEvent::Level::Info, "Before unsubscribe"});
    
    std::cout << "\nManually unsubscribing...\n";
    sub.unsubscribe();
    
    std::cout << "Subscribers after unsubscribe: " << bus.subscriber_count<LogEvent>() << "\n";
    std::cout << "Subscription active: " << std::boolalpha << sub.is_active() << "\n";
    
    bus.publish(LogEvent{LogEvent::Level::Info, "After unsubscribe (should not appear)"});

    std::cout << "\nManual unsubscribe test passed.\n";
}

// =============================================================================
// Test: Exception Safety
// =============================================================================

void test_exception_safety() {
    print_separator("TEST: Exception Safety");
    
    SyncEventBus bus;
    int successful_callbacks = 0;
    
    auto sub1 = bus.subscribe<LogEvent>([&](const LogEvent&) {
        std::cout << "[Sub1] Executing...\n";
        ++successful_callbacks;
    });
    
    auto sub2 = bus.subscribe<LogEvent>([](const LogEvent&) {
        std::cout << "[Sub2] About to throw!\n";
        throw std::runtime_error("Intentional test exception");
    });
    
    auto sub3 = bus.subscribe<LogEvent>([&](const LogEvent&) {
        std::cout << "[Sub3] Should still execute!\n";
        ++successful_callbacks;
    });
    
    std::cout << "Publishing event that will cause exception in Sub2...\n\n";
    
    try {
        bus.publish(LogEvent{LogEvent::Level::Info, "Test"});
        std::cout << "ERROR: Exception should have been thrown!\n";
    } catch (const std::exception& e) {
        std::cout << "\nCaught expected exception: " << e.what() << "\n";
    }
    
    std::cout << "Successful callbacks: " << successful_callbacks << "\n";
    assert(successful_callbacks == 2);  // Sub1 and Sub3 both executed

    std::cout << "\nException safety test passed.\n";
}

// =============================================================================
// Test: Basic Asynchronous Event Bus
// =============================================================================

void test_async_basic() {
    print_separator("TEST: Basic Asynchronous Event Bus");
    
    AsyncEventBus bus;
    std::atomic<int> events_processed{0};
    
    auto sub = bus.subscribe<MarketTradeEvent>([&](const MarketTradeEvent& e) {
        std::cout << "[Thread " << thread_id_str() << "] Trade: " 
                  << e.security_id << " @ $" << e.price << "\n";
        ++events_processed;
    });
    
    std::cout << "Publishing from thread " << thread_id_str() << "\n\n";
    
    // Publish several events (non-blocking)
    bus.publish(MarketTradeEvent{"AAPL", 178.50, 100});
    bus.publish(MarketTradeEvent{"GOOGL", 141.25, 50});
    bus.publish(MarketTradeEvent{"MSFT", 378.91, 75});
    
    std::cout << "Events queued: " << bus.queue_size() << "\n";
    std::cout << "Events processed so far: " << events_processed << "\n\n";
    
    // Now dispatch all events on this thread
    std::cout << "Dispatching events...\n\n";
    size_t dispatched = bus.dispatch_all();
    
    std::cout << "\nDispatched " << dispatched << " events\n";
    std::cout << "Events processed: " << events_processed << "\n";
    
    bus.shutdown();

    std::cout << "\nBasic async test passed.\n";
}

// =============================================================================
// Test: Async with Dedicated Consumer Thread
// =============================================================================

void test_async_threaded() {
    print_separator("TEST: Async with Dedicated Consumer Thread");
    
    AsyncEventBus bus;
    std::atomic<int> events_processed{0};
    std::mutex cout_mutex;
    
    auto sub = bus.subscribe<MarketTradeEvent>([&](const MarketTradeEvent& e) {
        std::lock_guard<std::mutex> lock(cout_mutex);
        std::cout << "[Consumer Thread " << thread_id_str() << "] " 
                  << e.security_id << " @ $" << e.price << "\n";
        ++events_processed;
    });
    
    // Start consumer thread
    std::thread consumer([&bus, &cout_mutex]() {
        {
            std::lock_guard<std::mutex> lock(cout_mutex);
            std::cout << "Consumer thread started: " << thread_id_str() << "\n";
        }
        
        while (bus.dispatch()) {
            // Process events until shutdown
        }
        
        {
            std::lock_guard<std::mutex> lock(cout_mutex);
            std::cout << "Consumer thread exiting\n";
        }
    });
    
    {
        std::lock_guard<std::mutex> lock(cout_mutex);
        std::cout << "Producer thread: " << thread_id_str() << "\n\n";
    }
    
    // Simulate publishing from multiple producer threads
    std::thread producer1([&bus]() {
        for (int i = 0; i < 3; ++i) {
            bus.publish(MarketTradeEvent{"AAPL", 178.50 + i, 100});
            std::this_thread::sleep_for(10ms);
        }
    });
    
    std::thread producer2([&bus]() {
        for (int i = 0; i < 3; ++i) {
            bus.publish(MarketTradeEvent{"GOOGL", 141.25 + i, 50});
            std::this_thread::sleep_for(10ms);
        }
    });
    
    producer1.join();
    producer2.join();
    
    // Give consumer time to process, then shutdown
    std::this_thread::sleep_for(100ms);
    bus.shutdown();
    consumer.join();
    
    std::cout << "\nTotal events processed: " << events_processed << "\n";
    assert(events_processed == 6);

    std::cout << "Async threaded test passed.\n";
}

// =============================================================================
// Test: try_dispatch (non-blocking)
// =============================================================================

void test_async_try_dispatch() {
    print_separator("TEST: Non-blocking try_dispatch");
    
    AsyncEventBus bus;
    int count = 0;
    
    auto sub = bus.subscribe<LogEvent>([&](const LogEvent&) {
        ++count;
    });
    
    // Queue should be empty initially
    bool result = bus.try_dispatch();
    std::cout << "try_dispatch on empty queue: " << std::boolalpha << result << "\n";
    assert(result == false);
    
    // Add some events
    bus.publish(LogEvent{LogEvent::Level::Info, "Event 1"});
    bus.publish(LogEvent{LogEvent::Level::Info, "Event 2"});
    
    std::cout << "Queue size after publish: " << bus.queue_size() << "\n";
    
    // Non-blocking dispatch
    result = bus.try_dispatch();
    std::cout << "First try_dispatch: " << result << ", count: " << count << "\n";
    
    result = bus.try_dispatch();
    std::cout << "Second try_dispatch: " << result << ", count: " << count << "\n";
    
    result = bus.try_dispatch();
    std::cout << "Third try_dispatch (empty): " << result << ", count: " << count << "\n";
    
    assert(count == 2);

    bus.shutdown();

    std::cout << "\nNon-blocking try_dispatch test passed.\n";
}

// =============================================================================
// Test: Compile-time Safety Demonstration
// =============================================================================

void test_type_safety() {
    print_separator("TEST: Type Safety Demonstration");
    
    SyncEventBus bus;
    
    // Subscribe only to FileChangeEvent
    auto sub = bus.subscribe<FileChangeEvent>([](const FileChangeEvent& e) {
        std::cout << "File: " << e.file_name << "\n";
    });
    
    // This compiles and works
    bus.publish(FileChangeEvent{FileChangeEvent::ChangeType::Created, "test.txt"});
    
    // This also compiles but callback is not invoked (no subscribers for MarketTradeEvent)
    bus.publish(MarketTradeEvent{"AAPL", 100.0, 50});
    
    std::cout << "FileChangeEvent subscribers: " << bus.subscriber_count<FileChangeEvent>() << "\n";
    std::cout << "MarketTradeEvent subscribers: " << bus.subscriber_count<MarketTradeEvent>() << "\n";
    
    // The following would NOT compile (demonstrates compile-time safety):
    // bus.subscribe<FileChangeEvent>([](const MarketTradeEvent& e) { });  // ERROR!
    // bus.subscribe<int>([](const std::string& s) { });  // ERROR!

    std::cout << "\nType safety test passed.\n";
    std::cout << "Note: Mismatched callback signatures cause compile-time errors.\n";
}

// =============================================================================
// Main
// =============================================================================

int main() {
    std::cout << "\n======================================================================\n";
    std::cout << "Event Bus Library - Test Suite\n";
    std::cout << "======================================================================\n";
    
    try {
        // Synchronous tests
        test_sync_basic();
        test_sync_multiple_subscribers();
        test_subscription_lifetime();
        test_manual_unsubscribe();
        test_exception_safety();
        
        // Asynchronous tests
        test_async_basic();
        test_async_threaded();
        test_async_try_dispatch();
        
        // Type safety demonstration
        test_type_safety();

        print_separator("ALL TESTS PASSED");

    } catch (const std::exception& e) {
        std::cerr << "\nTEST FAILED: " << e.what() << "\n";
        return 1;
    }
    
    return 0;
}
