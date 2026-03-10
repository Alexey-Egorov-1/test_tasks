# EventBusTask - High-Performance Event Bus Library

A C++20 event bus implementation with both synchronous and asynchronous event dispatching.

## Requirements

- **C++20 compiler** with full standard library support:
  - GCC 12+ (tested with GCC 12.3)
  - Clang 14+
  - MSVC 2022 (v143 toolset)
- **CMake 3.20+** (cross-platform build)
- **MSBuild** (Windows Visual Studio build)

## Project Structure

```
EventBusTask/
├── EventBusLib/           # Static library
│   ├── include/
│   │   ├── Dispatcher.h       # Lock-free per-event-type dispatcher
│   │   ├── EventBusSync.h     # Synchronous event bus
│   │   ├── EventBusAsync.h    # Asynchronous event queue + dispatch
│   │   └── Subscription.h     # RAII subscription handle
│   └── src/
│       ├── EventBusAsync.cpp
│       ├── EventBusLib.cpp
│       └── Subscription.cpp
└── src/
    └── main.cpp           # Demo application with 34 test cases
```

## Build and Run

### Linux/WSL (CMake)
```bash
# Configure
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build build

# Run tests
./build/EventBusTask
```

### Windows (Visual Studio)
```bash
# Using MSBuild from Developer Command Prompt
msbuild EventBusTask.sln /p:Configuration=Release /p:Platform=x64

# Or open EventBusTask.sln in Visual Studio and press F5
```

## Architecture Overview

### Core Components

#### 1. **Dispatcher\<EventT\>** (Lock-Free Publisher)
- **Pattern**: Copy-on-Write with `atomic<shared_ptr<vector>>`
- **Critical path**: Lock-free `publish()` using `memory_order_acquire`
- **Modifications**: Subscribe/unsubscribe copy entire vector under mutex

#### 2. **EventBusSync** (Type-Safe Synchronous Bus)
- Maps `std::type_index` → `Dispatcher<EventT>` instances
- `subscribe<EventT>(callback)` returns RAII `Subscription`
- `publish<EventT>(event)` dispatches immediately to all subscribers
- Thread-safe with `shared_mutex` on dispatcher map

#### 3. **EventBusAsync** (Queued Asynchronous Bus)
- Per-event-type queues with configurable max size (default: 1024)
- `publish<EventT>(event)` enqueues (non-blocking, drops on overflow)
- `dispatch<EventT>()` processes queued events using underlying `EventBusSync`
- Delegates actual callback invocation to sync bus

#### 4. **Subscription** (RAII Handle)
- Move-only, auto-unsubscribes on destruction
- Safe to unsubscribe from within callback

## Design Decisions and Trade-offs

### 1. Lock-Free Publish with Copy-on-Write

**Decision**: `Dispatcher` uses `atomic<shared_ptr<vector>>` with full vector copy on subscribe/unsubscribe.

**Rationale**:
- HFT priority: **Lock-free publish** on critical path (millions/sec)
- Typical usage: Long-lived subscriptions established at startup
- Subscribe/unsubscribe frequency: < 100/sec

**Trade-offs**:
|             Aspect             |                    Pros                    |                    Cons                |
|--------------------------------|--------------------------------------------|----------------------------------------|
| **Publish**                    | O(n) lock-free iteration, ~5-10ns overhead | Vector iteration (good cache locality) |
| **Subscribe/Unsubscribe**      | Simple, safe implementation                | O(n) copy + allocation                 |
| **Memory**                     | Single shared vector, no fragmentation     | Temporary duplicate during copy        |

**Alternatives Considered**:
1. **Linked list** (`std::forward_list`): O(1) insert, worse cache locality, still O(n) deletion
2. **Lock-free intrusive list**: Complex (hazard pointers/epoch-based reclamation), requires external libs

Copy-on-Write matches HFT pattern (infrequent modifications, frequent reads).

---

### 2. Memory Ordering: Release-Acquire

**Decision**: `subscribers_.store(copy, memory_order_release)` paired with `load(memory_order_acquire)` in publish.

**Rationale**:
- Default `store()` uses `memory_order_seq_cst` (~10-20 cycles overhead on x86-64)
- Release-acquire provides sufficient synchronization for publisher-subscriber pattern
- All modifications happen under mutex, eliminating need for sequential consistency

**Impact**: Reduced latency on subscribe/unsubscribe path while maintaining correctness.

---

### 3. Double-Checked Locking for Dispatcher Creation

**Decision**: `EventBusSync::getOrCreateDispatcher()` checks twice: once with read lock, again with write lock.

**Impact**: Prevents duplicate dispatchers → ensures all subscribers receive events.

---

### 4. EventBusAsync: std::any for Type Erasure

**Decision**: Use `std::deque<std::any>` for event queue storage.

**Trade-offs**:
|       Aspect       |                Benefit                |                Cost                |
|--------------------|---------------------------------------|------------------------------------|
| **Type Safety**    | Compile-time checks, no manual casts  | Runtime `any_cast` (~5-10ns)       |
| **Flexibility**    | Supports arbitrary event types        | Possible heap allocation per event |
| **API Simplicity** | Clean interface, no templates exposed | Virtual call overhead on dispatch  |

**Why Acceptable**:
- Async path is **not latency-critical** (events queued for later)
- Alternative (lock-free ring buffer) requires external libs or complex implementation

**HFT Alternatives**:
1. **Template specialization**: `std::deque<EventT>` per type (eliminates type erasure)
2. **Lock-free ring buffer**: Preallocated (e.g., `boost::lockfree::spsc_queue`), zero allocation
---

### 5. Thread-Safety Model for EventBusAsync

**Guarantees Documented**:
- **`publish()`**: Fully thread-safe, multiple threads can enqueue simultaneously
- **`dispatch()`**: Thread-safe but concurrent calls on same `EventT` cause non-deterministic event order
- **Recommended HFT pattern**: Single dispatch thread per event type
- **Memory visibility**: Mutex synchronization ensures published events are visible to dispatch
---

## Exception Safety

- **Subscriber callbacks**: Exceptions caught and logged, do not crash the bus
- **Self-unsubscribe**: Safe to call `subscription.unsubscribe()` from within callback
- **bad_any_cast**: Caught in `EventBusAsync::dispatch()`, event dropped with log

## Performance Characteristics

|      Operation      |    Complexity    |          Notes         |
|---------------------|------------------|------------------------|
| `publish()` (sync)  | O(n) lock-free   | n = subscriber count   |
| `subscribe()`       | O(n) under mutex | Full vector copy       |
| `unsubscribe()`     | O(n) under mutex | Full vector copy       |
| `publish()` (async) | O(1)             | Enqueue, drops if full |
| `dispatch()`        | O(k)             | k = queued events      |

## Testing

34 comprehensive test cases covering:
- Basic subscribe/publish flows
- Multi-threading (concurrent subscribe/unsubscribe/publish)
- Exception handling
- RAII and move semantics
- Recursive publish scenarios
- Stress tests (10k subscribers, 50k events)

Run with `./build/EventBusTask` or `x64/Release/EventBusTask.exe`.

## Limitations

1. **Subscribe/Unsubscribe O(n)**: Acceptable, but could use slot array for high churn
2. **No priority/ordering**: Events dispatched in subscription order
3. **Fixed queue size**: Async queues drop on overflow (configurable via `setMaxQueueSize<EventT>()`)
4. **Single dispatcher lifetime**: No explicit cleanup for unused event types
