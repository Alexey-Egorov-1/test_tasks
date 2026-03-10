# Event Bus Library

A type-safe publisher-subscriber library for C++23 with synchronous and asynchronous event delivery.

## Project Structure

```
event_bus/
├── include/
│   └── event_bus.hpp    # Header-only library (all implementation here)
├── src/
│   └── main.cpp         # Test suite demonstrating functionality
├── DESIGN.md            # Detailed design decisions and tradeoffs
├── CMakeLists.txt       # CMake build configuration
└── README.md            # This file
```

## Quick Build

```bash
# With CMake
mkdir build && cd build
cmake ..
make
```

## Usage Example

```cpp
#include "event_bus.hpp"

struct TradeEvent {
    std::string symbol;
    double price;
};

int main() {
    event_bus::SyncEventBus bus;
    
    // Subscribe (must store handle!)
    auto sub = bus.subscribe<TradeEvent>([](const TradeEvent& e) {
        std::cout << e.symbol << " @ " << e.price << "\n";
    });
    
    // Publish
    bus.publish(TradeEvent{"AAPL", 178.50});
    
    return 0;
}
```

## Key Features

- **Type-safe**: Wrong event/callback types → compile error
- **RAII subscriptions**: Auto-unsubscribe when handle goes out of scope  
- **Exception-safe**: One bad callback doesn't break other subscribers
- **Thread-safe**: Read-write locks allow concurrent publishes

## Files Summary

| File | Lines | Description |
|------|-------|-------------|
| `event_bus.hpp` | ~570 | Complete implementation |
| `main.cpp` | ~400 | Comprehensive test suite |
| `DESIGN.md` | ~250 | Design decisions & tradeoffs |
