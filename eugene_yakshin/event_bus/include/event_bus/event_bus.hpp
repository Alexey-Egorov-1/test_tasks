#pragma once

#include "sync_event_bus.hpp"
#include "async_event_bus.hpp"

#include <memory>


namespace event_bus {

/*
  Factory functions for creating EventBusses.

  Return a shared_ptr to ensure proper lifetime management.
  The returned bus is safe to use with SubscriptionHandles that may
  outlive the bus instance.

  Example:
    auto pBus = makeSyncBus();
    auto handle = pBus->subscribe<MyEvent>([](const auto& e) { ... });
    // Safe even if bus is destroyed before handle.
    // Store the handle to keep subscription alive.
    
  To ensure proper usage, treat [[nodiscard]] as error.
  Add this compiler flag: -Werror=unused-result
  
  Build and run tests with thread sanitizer:
  clang++ -std=c++23 -stdlib=libc++ -pthread -fsanitize=thread -g -O1 test_main.cpp -o test_tsan
  ./test_tsan
*/

[[nodiscard]] inline std::shared_ptr<SyncEventBus> makeSyncBus() {
    return std::make_shared<SyncEventBus>(SyncPrivateConstructorKey{});
}

[[nodiscard]] inline std::shared_ptr<AsyncEventBus> makeAsyncBus() {
    return std::make_shared<AsyncEventBus>(AsyncPrivateConstructorKey{});
}

}  // namespace event_bus
