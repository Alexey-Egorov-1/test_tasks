#include "lib/async_event_bus.hpp"
#include "lib/sync_event_bus.hpp"
#include <chrono>
#include <iostream>
#include <thread>

struct FileChangeEvent {
    std::string change_type;
    std::string file_name;
};

struct MarketTradeEvent {
    std::string security_id;
    double price;
    int quantity;
};

int main() {
    using namespace eventbus;

    // =========================================
    // Synchronous Event Bus
    // =========================================
    SyncEventBus<FileChangeEvent> fileBus;

    // Multiple subscribers for the same event type
    fileBus.subscribe([](const FileChangeEvent &e) {
        std::cout << "[Sync-1] File changed: " << e.file_name << " ("
                  << e.change_type << ")\n";
    });

    fileBus.subscribe([](const FileChangeEvent &e) {
        std::cout << "[Sync-2] Logging file event: " << e.file_name << '\n';
    });

    fileBus.subscribe([](const FileChangeEvent &e) {
        std::cout << "[Sync-3] Notifying user about file: " << e.file_name
                  << '\n';
    });

    fileBus.subscribe([](const FileChangeEvent &e) {
        std::cout << "[Sync-4] Updating UI for file: " << e.file_name << '\n';
    });

    std::cout << "\n=== Synchronous publish ===\n";
    fileBus.publish({"modified", "config.yaml"});

    // =========================================
    // Asynchronous Event Bus
    // =========================================
    AsyncEventBus<MarketTradeEvent> tradeBus;

    tradeBus.subscribe([](const MarketTradeEvent &e) {
        std::cout << "[Async-1] Trade: " << e.security_id << " @ " << e.price
                  << " x" << e.quantity << '\n';
    });

    tradeBus.subscribe([](const MarketTradeEvent &e) {
        std::cout << "[Async-2] Updating chart for " << e.security_id << '\n';
    });

    tradeBus.subscribe([](const MarketTradeEvent &e) {
        std::cout << "[Async-3] Writing trade to log: " << e.security_id
                  << '\n';
    });

    std::cout << "\n=== Asynchronous publish ===\n";
    tradeBus.publish({"XYZ", 190.45, 300});

    // simulating wait for another thread
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    tradeBus.dispatch();

    std::cout << "\nAll done.\n";
}
