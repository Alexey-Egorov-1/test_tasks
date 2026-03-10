# Event bus

## Overview

This project provides a thread-safe implementation of two event bus variants:

SyncEventBus
AsyncEventBus


## Design Decisions and Trade-offs

### Type Safety and Event Semantics

The asynchronous bus stores events by value inside the queue.
This ensures that queued work does not depend on the lifetime of external objects.
Because of this design, events are expected to be copyable or movable and should own their data rather than reference external state.

### Subscription Storage

Subscriber callbacks are stored in:

```cpp
unordered_map<type_index, vector<SubscriptionSlot>>
```

A std::vector was chosen instead of a linked container becausePublishing events requires iterating through all subscribers, where contiguous memory improves cache locality and iteration speed. Unsubscribe operations are assumed to be relatively rare.

### Callback Representation

Callbacks are stored using std::function to provide simple and safe API for users
The downside is higher memory overhead and potential heap allocations compared to lighter alternatives.


### Heap Allocation Overhead

The implementation performs several allocations during execution: std::function storage, Subscription containers, subscription and etc.
This can introduce latency in some scenarios. The current design favors reliability and clarity. allocation reduction would require custom allocators or specialized function wrappers.

### Error Handling

Currently, exceptions thrown by callbacks are skiped and rethrown only first after dispatch completes.
A potential extension is to expose an on_error hook that allows users to customize error handling.
