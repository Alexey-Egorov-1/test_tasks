# EventBus

This is an implementation of publisher-subscriber (observer) library.

This project provides:

- `SyncBus` — synchronous publish/subscribe
- `AsyncBus` — lock-free single-producer single-consumer event bus
- Zero dynamic allocation
- No `std::function`
- No virtual dispatch
- Bounded storage
- Cache-line aware layout
- Explicit memory ordering

The implementation is designed with low latency performance constraints in mind.

For a detailed explanation of all architectural and low-level design decisions, please read:

**`DESIGN_DECISIONS.md`**

This document describes the tradeoffs, concurrency model, memory ordering rationale, and architectural considerations.

---

## Requirements

- C++23 compatible compiler
- CMake ≥ 3.14

---

## Build Instructions

### Release build

```bash
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build .
```
