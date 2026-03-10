#include "eventbus/EventBusSync.hpp"
#include "eventbus/EventBusAsync.hpp"
#include "eventbus/EventBusMultithreadAsync.hpp"
#include "events/Events.h"
#include <iostream>
#include <thread>
#include <chrono>

using namespace eventbus;

void checkEventBusSync();
void checkEventBusAsync();
void checkEventBusMultithreadAsync();

int main() {
    checkEventBusSync();
    checkEventBusAsync();
    checkEventBusMultithreadAsync();
    return 0;
}

void checkEventBusSync() {
    std::cout << "=== Synchronous Event Bus ===\n";
    EventBusSync syncBus;

    syncBus.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
        std::cout << "[Sync][Handler 1] File: " << e.file_name << " operation " << static_cast<int>(e.change_type) << "\n";
    });

    auto sh = syncBus.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
        std::cout << "[Sync][Handler 2] File: " << e.file_name << " operation " << static_cast<int>(e.change_type) << "\n";
    });

    syncBus.subscribe<MarketTradeEvent>([](const MarketTradeEvent &e) {
        std::cout << "[Sync][Handler 3] Trade: id=" << e.security_id << " price=" << e.price
                  << " qty=" << e.quantity << "\n";
    });

    syncBus.publish(FileChangeEvent{FileChangeType::Modified, "main.cpp"});
    syncBus.publish(MarketTradeEvent{1234, 102.5, 50});

    syncBus.setErrorHandler([](const std::exception& e){
        std::cout << "Sync Callback error handled: " << e.what() << "\n";
    });
    
    //test error generation from subscriber
    syncBus.subscribe<int>([](const int &e) {
        throw std::runtime_error("Some error");
    });
    
    syncBus.publish(42);

    std::cout << "Unsubscribe [Handler 2].\n";
    syncBus.unsubscribe(sh);
    syncBus.publish(FileChangeEvent{FileChangeType::Deleted, "main.cpp"});
    
    std::cout << "Synchronous Event Bus check completed";
}

void checkEventBusAsync() {
    std::cout << "\n=== Asynchronous Event Bus ===\n";
    eventbus::EventBusAsync bus;

    bus.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::cout << "[Async][Handler 1] File: " << e.file_name << " operation " << static_cast<int>(e.change_type) << "\n";
    });

    bus.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::cout << "[Async][Handler 2] File: " << e.file_name << " operation " << static_cast<int>(e.change_type) << "\n";
    });

    std::cout << "Starting dispatcher loop...\n";

    std::atomic_bool stop_token {false};

    std::thread publisher([&]() {
        bus.publish(FileChangeEvent{FileChangeType::Created, "report.txt"});
        bus.publish(FileChangeEvent{FileChangeType::Modified, "report.txt"});
        bus.publish(FileChangeEvent{FileChangeType::Deleted, "report.txt"});
        
        //not a correct way to manage dispatch loop from publisher thread. Only for demo purpose
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        stop_token = true; 
    });

    while (!stop_token) {
        bus.dispatch(stop_token);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // to save CPU resources
    }

    publisher.join();
    std::cout << "Asynchronous Event Bus check completed";
}

void checkEventBusMultithreadAsync() {
    std::cout << "\n=== Asynchronous Multithread Event Bus ===\n";
    EventBusMultithreadAsync bus;

    bus.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
        std::cout << "[Async][Handler 1] File: " << e.file_name << " operation " << static_cast<int>(e.change_type) << "\n";
    });

    auto sh2 = bus.subscribe<MarketTradeEvent>([](const MarketTradeEvent &e) {
        std::cout << "[Async][Handler 1] [Thread " << std::this_thread::get_id() << "] Trade: id=" << e.security_id
                  << " price=" << e.price << " qty=" << e.quantity << "\n";
    });

    bus.subscribe<MarketTradeEvent>([](const MarketTradeEvent &e) {
        std::cout << "[Async][Handler 2] [Thread " << std::this_thread::get_id() << "] Trade: id=" << e.security_id
                  << " price=" << e.price << " qty=" << e.quantity << "\n";
    });

    bus.run(4);
    bus.publish(FileChangeEvent{FileChangeType::Created, "report.txt"});
    bus.publish(MarketTradeEvent{5678, 98.7, 200});
    bus.publish(MarketTradeEvent{1, 98.7, 50});
    bus.publish(MarketTradeEvent{2, 33.4, 400});
    bus.publish(MarketTradeEvent{3, 26, 10});
    bus.publish(MarketTradeEvent{4, 108.22, 1000});

    //sleep to handle existing events
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::cout << "Unsubscribe [Handler 1].\n";
    bus.unsubscribe(sh2);
    bus.publish(MarketTradeEvent{33, 8.4, 20});

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    bus.setErrorHandler([](const std::exception& e){
        std::cout << "Async Callback error handled: " << e.what() << "\n";
    });
    
    //test error generation from subscriber
    bus.subscribe<int>([](const int &e) {
        throw std::runtime_error("Some error");
    });
    
    bus.publish(42);

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    bus.stop();

    std::cout << "Done.\n";
}