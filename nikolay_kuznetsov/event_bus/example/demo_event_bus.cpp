#include <iostream>

#include "event_bus/async_event_bus.hpp"
#include "event_bus/events.hpp"
#include "event_bus/sync_event_bus.hpp"

int main() {
  using event_bus::FileChangeEvent;
  using event_bus::MarketTradeEvent;

  std::cout << "=== SyncEventBus ===\n";
  event_bus::SyncEventBus sync;

  auto s1 = sync.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
    std::cout << "[sync] FileChangeEvent: " << e.change_type << " "
              << e.file_name << "\n";
  });

  auto s2 = sync.subscribe<MarketTradeEvent>([](const MarketTradeEvent &e) {
    std::cout << "[sync] MarketTradeEvent: sec=" << e.security_id
              << " price=" << e.price << " qty=" << e.quantity << "\n";
  });

  sync.publish(FileChangeEvent{"Modified", "report.txt"});
  sync.publish(MarketTradeEvent{42, 101, 10});

  s1->unsubscribe();                                      // manual unsubscribe
  sync.publish(FileChangeEvent{"Deleted", "report.txt"}); // no output expected

  std::cout << "\n=== AsyncEventBus (dispatch on caller thread) ===\n";
  event_bus::AsyncEventBus async;

  auto a1 = async.subscribe<FileChangeEvent>([](const FileChangeEvent &e) {
    std::cout << "[async/dispatch] FileChangeEvent: " << e.change_type << " "
              << e.file_name << "\n";
  });

  auto a2 = async.subscribe<MarketTradeEvent>([](const MarketTradeEvent &e) {
    std::cout << "[async/dispatch] MarketTradeEvent: sec=" << e.security_id
              << " price=" << e.price << " qty=" << e.quantity << "\n";
  });

  async.publish(FileChangeEvent{"Created", "data.bin"});
  async.publish(MarketTradeEvent{7, 99, 250});
  async.publish(FileChangeEvent{"Modified", "data.bin"});

  std::cout << "Published 3 events; dispatching...\n";
  std::size_t n = async.dispatch();
  std::cout << "Dispatched: " << n << "\n";

  a2.reset();
  async.publish(MarketTradeEvent{7, 100, 1});
  async.dispatch(); // no output expected

  return 0;
}