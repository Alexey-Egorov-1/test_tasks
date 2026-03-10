# Event Bus Library - Design Document

## Overview

This document explains the key design decisions, tradeoffs, and rationale for the Event Bus library implementation. The library provides both synchronous and asynchronous publish-subscribe mechanisms with a focus on type safety, correctness, and ease of use.

---

## Core Design Principles

1. **Fail Early**: Catch errors at compile-time when possible, subscription-time when not
2. **Hard to Misuse**: API design that makes incorrect usage difficult or impossible
3. **Exception Safety**: One failing subscriber shouldn't break the entire system
4. **Clear Ownership**: Explicit thread semantics with no hidden behavior
5. **RAII Everywhere**: Resource management through object lifetimes

---

## Key Design Decisions

### 1. Type Erasure Strategy

**Decision**: Use `std::type_index` + `std::any` for event type identification and storage

**Alternatives Considered**:

| Approach | Pros | Cons |
|----------|------|------|
| **Full Template (EventBus<T>)** | Zero overhead, full compile-time safety | One bus per event type, can't mix events |
| **Virtual Base Class** | Simple polymorphism | Intrusive (events must inherit), vtable overhead |
| **std::variant** | Type-safe, no heap allocation | Fixed set of types, recompilation on new events |
| **std::any + type_index** ✓ | Flexible, multiple event types | Small runtime overhead (~10-20ns) |

**Rationale**: The assignment specifically requires publishing different event types to the same bus instance. `std::any` provides this flexibility with acceptable overhead for most use cases. For ultra-low-latency HFT, a template-based approach with separate buses would be preferable.

### 2. Callback Storage

**Decision**: `std::function<void(const EventT&)>` wrapped in type-erased container

**Alternatives Considered**:

| Approach | Pros | Cons |
|----------|------|------|
| **Raw function pointers** | No allocation, fast | No captures, no member functions |
| **Template-only callbacks** | Zero overhead | Complex API, hard to store heterogeneously |
| **std::function** ✓ | Flexible, idiomatic | Heap allocation for large captures |

**Rationale**: `std::function` provides the most user-friendly API, accepting lambdas (with captures), function pointers, and bound member functions. The allocation overhead is acceptable given the flexibility.

**Optimization Note**: For small lambdas (typically ≤24-32 bytes), `std::function` uses Small Buffer Optimization (SBO) and avoids heap allocation.

### 3. Subscription Management (RAII Handles)

**Decision**: Return `ScopedSubscription` handle that auto-unsubscribes on destruction

**Alternatives Considered**:

| Approach | Pros | Cons |
|----------|------|------|
| **Return subscription ID** | Simple, explicit | Easy to forget unsubscribe → leaks |
| **Weak callback references** | Auto-cleanup | Complex lifetime management |
| **RAII handle (move-only)** ✓ | Safe, automatic cleanup | Must store handle |

**Rationale**: The RAII approach makes it **impossible** to have dangling callbacks. If you forget to store the handle, the subscription is immediately cancelled—this is intentional. It's better to have no subscription than a dangling one.

```cpp
// This is safe - subscription lives as long as 'sub'
auto sub = bus.subscribe<Event>([](const Event&) { ... });

// This is also safe - subscription immediately cancelled (intentional!)
bus.subscribe<Event>([](const Event&) { ... });  // Warning: discarded return value
```

**Compiler Warning**: The `[[nodiscard]]` attribute generates warnings if the return value is ignored, alerting developers to the issue.

### 4. Thread Safety Model

**Decision**: `std::shared_mutex` (read-write lock) protecting subscriber map

**Alternatives Considered**:

| Approach | Pros | Cons |
|----------|------|------|
| **No thread safety** | Maximum performance | Unsafe for multi-threaded use |
| **std::mutex** | Simple, correct | Serializes all operations |
| **std::shared_mutex** ✓ | Concurrent reads | Slightly more overhead than mutex |
| **Lock-free (atomic ops)** | Highest throughput | Higher complexity, overkill for this use case |

**Rationale**: Read-write locks allow multiple concurrent `publish()` calls (readers) while requiring exclusive access for `subscribe()`/`unsubscribe()` (writers). In typical usage patterns, publishes far outnumber subscription changes.

**Snapshot Pattern**: When publishing, we take a snapshot of `shared_ptr<TypeErasedCallback>` under the lock, then release the lock before executing callbacks. This:
- Prevents deadlock if callback subscribes/unsubscribes
- Allows concurrent publications
- Means new subscriptions during publish won't receive current event (acceptable)
- **Thread-safe with dynamic subscriptions** - `shared_ptr` keeps callbacks alive during iteration

```cpp
// In publish() - actual implementation:
thread_local std::vector<std::shared_ptr<TypeErasedCallback>> snapshot;

{
    std::shared_lock lock(mutex_);  // Read lock
    snapshot.resize(callbacks.size());
    size_t idx = 0;
    for (const auto& entry : callbacks) {
        snapshot[idx++] = entry.callback;  // Copy shared_ptr (atomic refcount++)
    }
}                                          // Lock released

for (size_t i = 0; i < count; ++i) {
    snapshot[i]->invoke(event);            // Execute without lock
}
```

**Shared Ownership Solution**: Callbacks are stored as `std::shared_ptr<TypeErasedCallback>` in the subscribers map. This provides:

1. **Safety**: If a subscription is removed during `publish()`, the `shared_ptr` in the snapshot keeps the callback alive until iteration completes. No race condition, no use-after-free.

2. **Performance**: Copying `shared_ptr` is ~1 atomic increment (reference count), comparable to raw pointer cost but with automatic memory management.

3. **Simplicity**: No manual memory reclamation (hazard pointers, RCU, etc.) required. Standard C++ idiom.

**Performance Profile** (via Instruments profiling):
- Thread-local vector reuses capacity across calls → minimal allocations
- Snapshot operation is dominated by shared_ptr reference counting (atomic ops)
- Near-identical performance to raw pointers, but fully thread-safe

### 5. Exception Handling Strategy

**Decision**: Execute all callbacks, collect first exception, rethrow after completion

**Alternatives Considered**:

| Approach | Behavior | Tradeoff |
|----------|----------|----------|
| **Stop on first exception** | Remaining callbacks don't run | One bad actor breaks everything |
| **Swallow all exceptions** | Silent failures | Hard to debug |
| **Collect and rethrow** ✓ | All callbacks run, first exception propagates | Small overhead, predictable |
| **Callback per exception** | Full exception list | Complex API |

**Rationale**: In a pub-sub system, subscribers are independent. One subscriber's failure shouldn't prevent others from receiving the event. We collect the first exception and rethrow it after all callbacks complete, giving the publisher a chance to handle the error.

### 6. Async Threading Model

**Decision**: Producer pushes to queue, consumer calls `dispatch()` which executes on caller's thread

**Alternatives Considered**:

| Model | Description | Tradeoff |
|-------|-------------|----------|
| **Internal worker thread** | Bus owns dispatch thread | Hidden thread, complex lifecycle |
| **Thread pool** | Multiple workers | Callback execution order unclear |
| **Explicit dispatch()** ✓ | User controls dispatch thread | More control, clearer semantics |

**Rationale**: By requiring the user to call `dispatch()`, we give them explicit control over:
- Which thread runs callbacks (important for UI, specific core affinity, etc.)
- When callbacks run (can batch, throttle, or prioritize)
- Shutdown behavior (no hidden threads to manage)

```cpp
// Clear threading model:
// Producer threads call publish() (any thread)
// Consumer thread calls dispatch() (callbacks run on THIS thread)

std::thread consumer([&bus]() {
    while (bus.dispatch()) { }  // Callbacks execute here
});
```

---

## Non-Obvious Implementation Details

### Type-Erased Invoker Pattern

The `TypeErasedCallback` class stores both the typed callback AND a type-erased invoker function:

```cpp
class TypeErasedCallback {
    std::any callback_;  // The actual std::function<void(const T&)>
    std::function<void(const std::any&, const std::any&)> invoker_;
};
```

The invoker is a lambda created at subscription time that knows how to cast both the callback and event back to their original types. This avoids runtime type switching.

### Subscription ID Generation

We use a static atomic counter for globally unique subscription IDs:

```cpp
inline SubscriptionId generate_subscription_id() {
    static std::atomic<SubscriptionId> counter{0};
    return ++counter;
}
```

This is thread-safe and guarantees unique IDs across all event bus instances.

### Event Queue for Async

The `EventQueue` stores `{type_index, std::any}` pairs, allowing mixed event types in a single queue while preserving type information for dispatch.

---

## Performance Characteristics

| Operation | SyncEventBus | AsyncEventBus |
|-----------|--------------|---------------|
| `subscribe()` | O(1) amortized, write lock | Same |
| `unsubscribe()` | O(n) subscribers, write lock | Same |
| `publish()` | O(n) callbacks executed | O(1) queue push |
| `dispatch()` | N/A | O(n) callbacks executed |

### Memory Overhead

- Per subscription: ~96 bytes (callback + type-erased invoker + metadata)
- Per queued event: ~48 bytes + event size
- Mutex overhead: ~40 bytes per bus instance

---

## Limitations and Future Improvements

### Current Limitations

1. **No event filtering**: Subscribers receive all events of subscribed type
2. **No priority ordering**: Callbacks execute in subscription order
3. **Single exception**: Only first exception is captured and rethrown
4. **No weak subscriptions**: Can't auto-unsubscribe when object is destroyed

### Potential Improvements

1. **Event filtering**: `subscribe<T>(predicate, callback)`
2. **Priority levels**: `subscribe<T>(callback, Priority::High)`
3. **Weak subscriptions**: Using `std::weak_ptr` to subscriber object
4. **Lock-free queue**: For higher throughput async bus
5. **Batched dispatch**: Process multiple events atomically

---

## Usage Recommendations

### For Low-Latency Systems

1. Use `SyncEventBus` when possible (no queue overhead)
2. Consider separate buses per event type to avoid type erasure
3. Pre-allocate subscriber capacity if known
4. Pin dispatch thread to specific core

### For Correctness

1. **Always store subscription handles** (compiler warns if you don't)
2. **Don't throw from callbacks** unless intentional
3. **Call `shutdown()` before async bus destruction**
4. **Document which thread calls `dispatch()`**

---

## Conclusion

This implementation prioritizes **correctness and safety** over raw performance. The design choices favor:

- Compile-time errors over runtime errors
- Safe defaults over fast defaults
- Explicit behavior over implicit behavior

For HFT production systems, targeted optimizations (lock-free queues, template-based single-type buses, custom allocators) could improve performance while maintaining the safety guarantees.
