# Event Bus Design Document
## Detailed Design Decisions, Tradeoffs and Rationale

This document describes the architectural and implementation decisions made in the SyncBus/AsyncBus event bus implementation.

The focus of this design is:

- Deterministic latency
- Zero dynamic allocation
- Bounded memory
- Cache locality
- Explicit concurrency model
- Compile-time safety
- Minimal synchronization overhead

Non-trivial design decisions are analyzed with:

- Arguments in favor
- Arguments against
- Final reasoning and justification
- Relevant code snippets

---

### 1. Static Event set (variadic template)

```cpp
template<typename... Events>
class AsyncBus {
    std::tuple<AsyncChannel<Events>...> channels_;
};
```

#### Arguments in Favor

1. Compile-time dispatch.
2. No runtime type checks.
3. No RTTI.
4. No dynamic registry.
5. No type erasure for event types.
6. Invalid event types fail at compile time.
7. Allows full inlining of channel access.

#### Arguments Against

1. Events cannot be added dynamically.
2. Larger compile times.
3. Potential binary size increase with many event types.

#### Final Decision

It's supposed that in lib user environments, the set of events is known at compile time and rarely changes dynamically. 
Static polymorphism eliminates runtime overhead and ensures full type safety.  
Dynamic event systems introduce unpredictable branching and memory indirection, which is undesirable in low-latency systems.

### 2. Uniqueness of Event types

```cpp
static_assert(are_unique<Events...>::value);
```

#### Arguments in Favor

1. Prevents ambiguous std::get<T> usage.
2. Avoids undefined compile-time tuple behavior.
3. Improves API safety.

#### Arguments Against

1. Slightly more template metaprogramming complexity.

#### Final Decision

Without this assertion, duplicate types produce confusing compiler diagnostics. 
Compile-time validation improves robustness and developer experience.

### 3. Concept of channels (Event isolation)

Each event type has its own channel:

```cpp
AsyncChannel<Event>
```

#### Arguments in Favor

1. Complete isolation of event flows.
2. Independent queues per event type.
3. Avoids dynamic dispatch or tagging.
4. Improved cache locality (only relevant channel touched).
5. Avoids contention across unrelated event types.

#### Arguments Against

1. Slightly larger memory footprint.
2. Slightly more complex internal architecture.

#### Final Decision

Channel isolation improves predictability and avoids cross-event interference. 
A unified queue with tagged events would introduce additional branching and cache pollution.

### 4. Private Inheritance for Channels

Channels are accessed via:
```cpp
std::get<AsyncChannel<Event>>(channels_)
```

Private composition is preferred over exposing channels publicly.

#### Arguments in Favor

1. Encapsulation of concurrency model.
2. Prevents misuse of internal channel API.
3. Keeps external interface minimal.

#### Arguments Against

1. Slightly less flexible for advanced users.

#### Final Decision

The bus abstraction should control publishing and dispatch semantics. 
Exposing channels would leak concurrency guarantees and weaken invariants.

### 5. Why SPSC queue

AsyncBus decouples producer and consumer:
```cpp
publish()  // non-blocking
dispatch() // executed separately
```

#### Arguments in Favor

1. Eliminates blocking in hot producer path.
2. Avoids mutex.
3. Removes need for condition variables.
4. Enables batching.
5. Avoids priority inversion.
6. Ensures deterministic producer latency.

#### Arguments Against

1. Requires explicit dispatch.
2. Possible queue overflow.
3. Requires concurrency reasoning.

#### Why not mutex/condition variable?
1. Mutex introduces kernel involvement under contention.
2. Condition variables add unpredictable wake-up latency.
3. MPSC introduces CAS loops and additional synchronization cost.

#### Final Decision

SPSC queue gives lowest synchronization overhead while preserving correctness in the defined concurrency model.

### 6. Why SPSC instead of MPSC
#### Arguments in Favor

1. No CAS loops.
2. Only two atomics (head, tail).
3. Minimal memory ordering.
4. Higher throughput.
5. Lower jitter.

#### Arguments Against

1. Single producer limitation.
2. Requires documented usage constraints.

#### Final Decision

The problem statement does not require multi-producer semantics. SPSC significantly reduces complexity and latency.

### 7. Alignment of head_ and tail_ with alignas(64)
```cpp
alignas(64) std::atomic<size_t> head_;
alignas(64) std::atomic<size_t> tail_;
```

#### False sharing cause

False sharing occurs when two cores modify different variables located in the same cache line. 
Even if the variables are logically independent, cache coherency protocols cause cache line invalidations between cores.

#### In this case:

- Producer updates head_
- Consumer updates tail_

If both share the same cache line:

- Every store causes cross-core invalidation
- Latency increases significantly
- Throughput drops

#### Arguments in Favor

1. Prevents cache line ping-pong.
2. Stabilizes latency under load.
3. Reduces coherence traffic.

#### Arguments Against

1. Increased memory usage.
2. Larger object footprint.

#### Final Decision

In SPSC, head and tail are written by different cores. Separating them into different cache lines eliminates false sharing.

### 8. Why custom queue instead of boost lockfree structs
#### Arguments in Favor 

1. Full control over memory layout.
2. Zero dynamic allocation.
3. Minimal API surface.
4. Predictable memory ordering.
5. No dependency overhead.

#### Arguments Against
1. More implementation effort.
2. Risk of concurrency bugs.
3. Reimplementing existing solution.

#### Final Decision

Boost lockfree containers:

- Support more general concurrency models.
- May allocate internally.
- Include additional complexity not required here.

A minimal SPSC queue is faster, easier to reason about, and better aligned with system requirements.

### 9. Memory Ordering and Happens-Before
```cpp
head_.store(next, std::memory_order_release);
tail_.load(std::memory_order_acquire);
```

#### Happens-before relationship

Release-Acquire establishes a happens-before relationship:

Producer:

- Writes event into buffer.
- Performs store(head, release).

Consumer:

- Performs load(head, acquire).

Acquire guarantees:

- All writes before release are visible after acquire.

Thus:
Event construction happens-before event consumption.

#### Why not seq_cst?

Sequential consistency:

- Stronger ordering.
- More expensive.
- Unnecessary for SPSC correctness.

#### Final Decision

Release/Acquire is the minimal sufficient synchronization primitive.

### 10. Subscriber storage without object pointer

Subscriber storage uses index-based placement rather than storing object pointer directly.

#### Rationale

Instead of:

```cpp
void* object;
```

Compactly packed storage with index arithmetic is used.

#### Arguments in Favor

1. Smaller subscriber struct.
2. More subscribers per cache line.
3. Improved spatial locality.
4. Reduced L1 data pressure.
5. Better scaling for multiple subscribers.

#### Arguments Against

1. Requires pointer arithmetic.
2. Slightly more complex invocation.
3. Additional arithmetic instruction.

#### Final Decision

In hot dispatch loops, loading more subscribers per cache line reduces memory latency. 
Modern CPUs execute address calculation efficiently.

Cache locality should outweigh minimal arithmetic cost, but the exact performance benefits should be measured in fact.  

### 11. Manual type erasure in SubscriberStorage

Instead of `std::function`, there is a pointer stored:
```cpp
void (*invoke)(void*, const Event&) noexcept;
```

#### Arguments in Favor

1. No heap allocation.
2. No dynamic polymorphism.
3. Smaller footprint.
4. Fully deterministic behavior.
5. Predictable performance.

#### Arguments Against

1. More complex implementation.
2. Less generic than std::function.

#### Final Decision

Manual type erasure provides:

- Compile-time known invocation.
- Zero allocator noise.
- No small-object-optimization branching.

In performance critical systems, `std::function` should be avoided in hot paths.

### 12. Why `const Event&` in invoke Signature

```cpp
void (*invoke)(void*, const Event&) noexcept;
```

#### Arguments in Favor

1. No copying.
2. Works for both lvalue and rvalue publish.
3. Avoids moving multiple times when multiple subscribers exist.
4. Guarantees event immutability during dispatch.

#### Arguments Against

1. Prevents subscriber from modifying event.
2. Cannot consume move-only event destructively.

#### Final Decision

Events should be immutable once published. Multiple subscribers must observe identical state.

Move-only events are moved into queue storage; dispatch passes const reference to ensure consistency.

### 13. Dual publish API (publish_obj / publish_emplace)

Two interfaces:

```cpp
publish_obj(Event&&)
publish_emplace(Args&&...)
```

#### Arguments in Favor

1. Allows in-place construction.
2. Avoids temporary object.
3. Perfect forwarding.
4. Supports both object and constructor arguments.
5. Minimizes copies.

#### Arguments Against

1. Slight API complexity.
2. Template bloat.

#### Can it be avoided?

Only emplace-style API could be implemented, but object overload:

- Improves readability.
- Avoids ambiguous template deduction.
- Makes intent explicit.

#### Final Decision

Both versions maximize usability without sacrificing performance.

### 14. Type Requirements on Event

Considerations:

- Should Event be default-constructible?
- Should it be copyable?
- Should it be movable?

#### Final Constraints

1. No default constructor required.
2. Copy ctor/op= not required.
3. Move ctor/op= not required (emplace construction).
4. Event must be constructible in-place from provided arguments.

#### Implementation Strategy

Queue stores raw memory.
Objects are constructed with:

```cpp
std::construct_at(ptr, std::forward<Args>(args)...);
```

Destroyed explicitly after consumption.

#### Why?

Avoids default construction requirement and supports move-only types.

### 15. Use of std::construct_at and std::launder
```cpp
std::construct_at(ptr, ...);
std::launder(reinterpret_cast<T*>(...));
```
#### Why needed

When constructing into raw storage:

- Strict aliasing rules apply.
- Object lifetime must be formally started.
- Accessing memory without launder may be UB according to specification.

#### Arguments in Favor

1. Standard-compliant lifetime management.
2. Avoids undefined behavior.
3. Required for manual storage management.

#### Arguments Against

1. More verbose code.
2. Less intuitive than normal object usage.

#### Final Decision

Manual storage requires strict lifetime correctness. These utilities ensure conformance with C++ object model.

### 16. Decoupled dispatch() in AsyncBus

```cpp
void dispatch();
```

Producer does not invoke handlers directly.

#### Arguments in Favor

1. Full producer-consumer decoupling.
2. No producer-side callback execution.
3. Allows batching.
4. Avoids priority inversion.

#### Arguments Against

1. Requires explicit dispatch call.
2. Slightly more complex lifecycle.

#### Why not inline dispatch?

Inline dispatch would:

- Execute subscriber logic in producer thread.
- Increase jitter.
- Break isolation guarantees.

### 17. Cost of std::apply in dispatch_impl

```cpp
std::apply(...)
```

#### Runtime Cost

Zero runtime cost, because it's fully compile-time unrolled.

#### Arguments in Favor

1. Compile-time iteration.
2. No virtual calls.
3. Clean implementation.

#### Arguments Against

1. Slight template verbosity.

#### Final Decision

std::apply generates direct calls with no runtime overhead.

### 18. Bounded capacity and fail as earlier as possible
Queue overflow returns false.

Subscriber overflow terminates.

#### Arguments in Favor

1. No silent reallocation.
2. Deterministic memory.
3. Immediate failure on design violation.

#### Arguments Against

1. Less flexible.
2. Requires careful configuration.

#### Final Decision

Fail-fast is preferred in low latency systems over silent degradation.

### 19. std::array storage instead of std::vector

Queue storage is implemented using `std::array` storage rather than `std::vector`.

#### Arguments in Favor

1. No heap usage eliminates allocator jitter, contention, and page faults.
2. Capacity is fixed at compile time. No resizing, no reallocation, no growth policy.
3. Predictable latency
4. Objects are stored contiguously in a fixed buffer with no additional control block.
5. Supports non-movable / non-copyable types (std::construct_at)

#### Arguments Against

Fixed capacity.

1. Larger object size (buffer embedded in queue).
2. Less flexible than dynamically growing containers.

#### Final Decision
Using static storage ensures:

- Zero heap interaction
- Deterministic performance
- Stable memory layout
- No reallocation

In low-latency bounded and predictable behavior is more important than flexibility.

### 20. Power-of-two queue capacity

The SPSCQueue capacity is strictly required to be a power of two (e.g., 1024, 2048).

#### Arguments in Favor

1. Replaces the expensive modulo operator (%) with a bitwise AND (&).
2. Eliminates variable latency caused by the div instruction, which can take 20–80 cycles depending on the CPU.
3. Allows the use of a simple bitmask to handle wrap-around in a circular buffer.

#### Arguments Against

Inflexibility: The user cannot fine-tune the memory usage to exact byte counts.

#### Final Decision
A bitwise mask is a single-cycle operation, ensuring the "hot path" of event publishing remains as fast as possible.

### 21. pop_and_visit for event consumption

Instead of `pop(Event& out)`, the queue uses a `pop_and_visit(Visitor&& visitor)`
method that executes the callback directly on the data inside the queue's buffer.

#### Arguments in Favor

1. The event is never copied or moved out of the queue's internal storage (Zero-Copy).
2. By processing the event "in-place," we avoid touching an extra memory location (the out parameter), which keeps the L1 cache cleaner.
3. The event's destructor is called only after all subscribers have finished processing, ensuring memory safety for non-trivial types without extra buffering.

#### Arguments Against

1. The slot in the queue remains occupied (the tail pointer doesn't move) until the visitor function returns.

#### Final Decision

The pop_and_visit pattern is the way to achieve "zero-copy" data path between threads.

## Summary
The implementation prioritizes:

- Determinism
- Cache locality
- Explicit concurrency
- Compile-time safety
- Minimal synchronization
- No dynamic memory
- Predictable latency
  
Tradeoffs intentionally sacrifice flexibility for performance predictability.

This aligns well with expectations in hft infrastructure where microseconds and jitter stability 
matter more than runtime extensibility.
