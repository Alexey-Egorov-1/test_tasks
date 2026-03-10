# List of bugs in the original program
The list of bugs is distributed across file names for convenience. Please check the following found bugs:

## book.hpp:
#### 1. Missing semicolon after enum
Code Fragment
```cpp
enum Side {
    Buy = 0,
    Sell = 1
}
```
Problem

Missing semicolon after enum declaration, so that's a compilation error.

#### 2. Use enum class instead of plain enum
Code Fragment
```cpp
enum Side {
    Buy = 0,
    Sell = 1
};
```
Problem

Plain enums:

- pollute global namespace
- implicitly convert to int
- unsafe in overload resolution
- no type safety

Type-safety is important.

Need to explicitly specify underlying type:

Fix
```cpp
enum class Side : uint8_t {
    Buy,
    Sell
};
```

#### 3. Missing #pragma once
Code Fragment: book.hpp

Problem

- Header is not protected against multiple inclusion.

Fix

Need to add `#pragma once` or classic include guards.

#### 4. PriceLevel::empty() is incorrect
Code Fragment
```cpp
bool empty() const
{
    return px == std::numeric_limits<double>::quiet_NaN();
}
```
Problems

- NaN is never equal to anything, including itself.
- This function always returns false.

This is a logical bug.

Alternatives

- Use std::isnan(px)
- Use explicit flag
- Use sentinel state

#### 5. Using double for Price and Amount
Code Fragment
```cpp
double px;
double amt;
```
Problem

Floating point:

- rounding errors
- non-deterministic comparisons
- precision drift
- not reproducible across platforms

Bybit provides scale values for price and quantity that corresponds to a particular ticker 
(https://bybit-exchange.github.io/docs/v5/market/instrument).
So, price/qty can be stored as fixed-point integers. Note: amt could be renamed to qty. 

In low latency systems, double is usually unacceptable. 
Integer arithmetic is generally faster and more deterministic because it has lower instruction latency, 
higher throughput in the ALU, and avoids the costly overhead of handling floating-point edge cases

Fix
```cpp
int64_t px;
int64_t amt;
``` 

Scaled externally.

#### 6. Using NaN as sentinel
Code Fragment

```cpp
px{std::numeric_limits<double>::quiet_NaN()}
```
Problem

- Requires FP classification checks
- Breaks deterministic behavior
- Slower than integer sentinel
- Complicates comparisons
- Not needed

Alternatives

- explicit bool valid
- maintain current size
- use zero amount as empty

Fix

Remove NaN entirely. Maintain logical size.

#### 7. No tracking of current depth
Code Fragment

Entire class Book

Problems

- There is no member storing how many levels are currently valid.
- shuffleLevels() always operates on full MAX_NUM_LEVELS.

This means:

- deletes may shift uninitialized memory
- inserts may shift empty garbage
- logical depth is unknown
- This breaks correctness.

Alternatives

- Maintain size_t bidSize, askSize
- Operate only on active prefix

Fix

Add:

```cpp
size_t bidSize = 0;
size_t askSize = 0;
```

And use them in operations

#### 8. Unsafe memmove usage without static assertion
Code Fragment
```cpp
std::memmove(...)
```
Problem

- memmove requires trivially copyable types.
- currently PriceLevel is trivially copyable, but not guaranteed in future changes.
- No protection against accidental breakage.

Fix

```cpp
static_assert(std::is_trivially_copyable_v<PriceLevel>)
```

#### 9. C-style cast
Code Fragment
```cpp
char* levels = (char*)(...)
```
Problem

C-style cast:

- may silently perform reinterpret_cast
- bypasses const safety
- unsafe

Alternatives

- reinterpret_cast<char*>
- or better to avoid cast entirely

Fix

Use:

```cpp
auto* levels = reinterpret_cast<char*>(...);
```

Better: remove cast and use typed pointer arithmetic

#### 10. Casting to char* is unnecessary
Code Fragment
```cpp
char* levels = (char*)(...).data();
```
Problems

- memmove accepts void*. Casting to char* is pointless.
- also manual sizeof(PriceLevel) arithmetic is unnecessary and error-prone.

Alternatives

Use typed pointers:

```cpp
auto* arr = (side == Side::Buy ? bidLevelsArr.data() : askLevelsArr.data());
std::memmove(arr + toIdx, arr + fromIdx, count * sizeof(PriceLevel));
```

#### 11. Potential undefined behavior on indexing
Code Fragment
```cpp
PriceLevel& level(Side side, size_t l)
```
Problems

- No bounds checking.
- Possible OOB access.

Fix

```cpp
assert(l < depth())
```

#### 12. Branch duplication (side == Buy ? ...)
Code Fragment

Repeated ternary expressions like `side == Buy ? ...`.

Problems

- Code duplication
- Hard to maintain
- Extra branch cost
- Ugly API

Alternatives

- Helper function returning reference to correct array
- Switch on enum
- Use pointer to array

Fix

```cpp
auto& arr = getArray(side);
```

#### 13. No noexcept where appropriate

Functions like:

```cpp
clear()
depth()
empty()
```

Should be noexcept.

Low-latency infra requires exception guarantees.

#### 14. Inconsistent constexpr Usage
Code Fragment
```cpp
constexpr void clear()
constexpr size_t depth() const
```

Problem

- clear() is not meaningful constexpr in runtime context
- inconsistent usage
- confusing intent

Alternatives

- remove constexpr
- or make whole type constexpr-friendly

Fix

Remove constexpr from runtime-only functions.

#### 15. Type int used in loop over size_t
Code Fragment
```cpp
for (int d = 0; d < depth(); ++d)
```
Problem

- Signed/unsigned mismatch.
- Possible warning.

Fix

```cpp
for (size_t d = 0; d < depth(); ++d)
```

#### 16. MAX_NUM_LEVELS not validated

Problem

- Could instantiate Book<0>.
- Breaks logic.

Fix
```cpp
static_assert(MAX_NUM_LEVELS > 0);
```

#### 17. Memory layout not optimized for cache
Code Fragment
```cpp
std::array<PriceLevel, MAX_NUM_LEVELS> bidLevelsArr;
std::array<PriceLevel, MAX_NUM_LEVELS> askLevelsArr;
```
Problem

- AoS layout (px, amt together). 

Better layout for matching engines: SoA (two arrays: px[], qty[])
Better SIMD/cache behavior.

#### 18. Missing order invariant enforcement between Book and BookBuilder

The requirements for order book are the following:

- bids must be strictly sorted in descending order
- asks must be strictly sorted in ascending order
- best bid must never cross best ask
- No duplicate price levels per side.
- Book must not exceed BYBIT_DEPTH levels.
- Level 0 must always represent the best price.

These invariants are violated:
1. Client blindly feeds deltas into:
```cpp
builder_->applyDelta(...)
```
But there is:

- No contract enforcement-
- No post-condition validation
- No structural verification

If:

- Exchange sends out-of-order deltas
- Snapshot missing
- Delta applied before snapshot
- Builder inserts incorrectly
- Removal shifts incorrectly

The book can silently become unsorted.
And then:

```cpp
book_.level(Side::Buy, 0)
```

Will no longer be the best bid. That corrupts trading logic immediately.
2. No snapshot handling before applying deltas

Bybit orderbook protocol requires:

- Snapshot message
- Then incremental deltas

But handleMessage:

- Does not differentiate snapshot vs delta
- Applies everything as delta
- If deltas are applied before snapshot, book invariants are undefined.

This is a protocol-level invariant violation. Also will be mentioned later in this doc. 

3. No sequence number validation

Bybit provides sequence numbers.

Without sequence validation:

- Out-of-order packets
- Dropped packets
- Replayed packets
- Can corrupt ordering.
- No detection mechanism exists.

So, if:

- Delta message is missed
- or received deltas are out of order
- or process them in wrong order

Then incorrect delta may be applied and the book will be corrupted.

Design incomplete. So, the book state doesn't show correct state of the real remote data. 

#### 19. No const overload for level()

Missing:

```cpp
const PriceLevel& level(...) const;
```

This limitates the usage of this method from const context. 


## bybit/bookbuilder.hpp/cpp:

#### 1. Undefined behavior: reverse loop with unsigned type
Code Fragment
```cpp
for (auto idx = book->depth() - 1; idx >= 0; idx--)
```
Problem

- book->depth() returns size_t. Therefore idx deduces to size_t.
- condition `idx >= 0` is always true for unsigned types.

When idx reaches 0:
- idx-- wraps to SIZE_MAX
- loop becomes infinite
- undefined behavior via out-of-bounds access

This is a serious bug.

Alternatives

- Use signed type
- Use reverse iteration pattern
- Use decrement-before-check idiom

Fix

```cpp
for (int idx = static_cast<int>(book->depth()) - 1; idx >= 0; --idx)
```

#### 2. No snapshot support (architectural problem)

Bybit documentation says that there 2 types of events may be received - snapshot and delta. 

Problem

- there is no snapshot handling API implemented.

This makes the class incomplete relative to its documentation and Bybit protocol requirements.

Orderbook building without proper snapshot initialization leads to:

- corrupted state
- delta misalignment
- incorrect book reconstruction

Fix

Implement missing logic:

```cpp
void applySnapshot(const SnapshotMessage&);
```

#### 3. Incorrect delta semantics
Code Fragment
```cpp
if (px_cmp == 0) {
    lvl.px = px;
    lvl.amt = amt;
    if (remove) {
        book->deleteLevel(side, idx);
    }
    return;
}
```
Problem

Bybit rules:

- If amount == 0 -> delete
- If exists -> update
- If not exists -> insert

Current logic:

- Accepts external remove flag
- Does not validate amt == 0
- Updates then deletes (redundant)
- Does not verify book ordering invariants

Semantic coupling is wrong: exchange logic should not rely on caller-provided boolean.

Fix

Remove `remove` parameter entirely:

```cpp
bool remove = (amt == 0);
```

#### 4. Floating-point price comparison is unsafe
Code Fragment
```cpp
static inline int pxCmp(double left, double right)
```
Problem

- Comparing doubles `left == right` is unreliable due to precision errors.

This may cause:

- duplicate levels
- failure to match existing price
- book corruption

In such systems, price comparison should be exact.

Fix

Change API to:

```cpp
void applyDelta(Side side, int64_t px, int64_t amt);
```

#### 5. pxCmp branching
Code Fragment
```cpp
static inline int pxCmp(double left, double right)
{
    if (left > right) {
        return 1;
    } else if (left == right) {
        return 0;
    } else {
        return -1;
    }
}
```

Problems

- Branch-heavy compare. Should be single-lined - it will be faster because it is branchless, 
allowing the CPU to avoid performance penalties from branch misprediction by replacing conditional jumps 
with simple arithmetic instructions.
- Not constexpr
- Not noexcept

Alternatives

- can be replaced with (left > right) - (left < right)
- use spaceship operator (since C++20, so can be used also)

Fix

```cpp
static constexpr int pxCmp(double left, double right) noexcept
{
    return (left > right) - (left < right);
}
```

#### 6. Raw Pointer Instead of Reference
Code Fragment
```cpp
Book<200>* book;
```
Problems

- Ownership unclear
- Nullable pointer
- No null check
- No reason for optionality


Alternatives

- Book<200>&
- std::reference_wrapper
- smart pointer if ownership

Fix

```cpp
Book<200>& book;
```

#### 7. Hardcoded Book depth
Code Fragment
```cpp
Bookbuilder(Book<200>* _book);
Book<200>* book;
```

Problem

- Depth is hardcoded.

This:

- prevents reuse
- prevents unit testing with smaller books
- violates DRY
- makes template parameter meaningless

Alternatives

- template Bookbuilder on depth
- accept Book<N>&
- use alias constant

Fix 

```cpp
template<size_t N>
class Bookbuilder {
    Book<N>& book;
};
```

#### 8. Missing null check in constructor

Code Fragment
```cpp
Bookbuilder::Bookbuilder(Book<200>* _book): book(_book)
```
Problem

- if _book == nullptr, later dereference causes UB.

Fix

- assert non-null
- or use reference instead

#### 9. Linear search is O(N) per delta
Code Fragment

For-loop

Problem

Each delta:

- worst-case 200 comparisons
- not scalable for large books
- not optimal for high-frequency requirements 

Fix

- Binary search (book should be always sorted, data comes also sorted from bybit)

#### 10. Logic fails if Book is not fully packed
Code Fragment
```cpp
if (lvl.empty()) {
    continue;
}
```
Problem

Algorithm assumes:

- non-empty levels packed at beginning
- empty levels at end

But Book does not enforce this invariant.

If structure is corrupted then algorithm breaks.

#### 11. lvl.px = px Redundant

Code Fragment
```cpp
lvl.px = px;
```

Problem

- If px_cmp == 0, prices are already equal.

Redundant write.

Minor but unnecessary.

#### 12. else continue; Redundant
Code Fragment
```cpp
else {
    continue;
}
```
Problem

Unnecessary, because loop continues by default.

#### 13. Branch prediction hints
Code Fragment
```cpp
if (lvl.empty())
```
Problem

In real orderbook:

- most levels are non-empty
- empty case rare

If it was assumed that the logic with this if is correct, then it should be marked with unlikely hint.

Fix
```cpp
if (lvl.empty()) [[unlikely]]
```

#### 14. No const correctness
Code Fragment

```cpp
applyDelta
```

Problem:

- Not marked noexcept
- Not marked final
- pxCmp not noexcept

Low-latency code should declare exception guarantees.
This enables more compiler optimizations and prevent costly stack unwinding overhead, ensuring deterministic execution timing.

#### 15. No thread safety model

Bookbuilder:

- modifies shared Book
- no locking/lock free mechanisms to protect
- no thread model documented

Unsafe if used from multiple threads. So, it's a problem for potential future app extensions.

#### 16. Constructor could be defined in one file

Code Fragment
```cpp
Bookbuilder(Book<200>* _book);
```

Definition in cpp trivial, so no reason to separate.

#### 17. No validation of book capacity

Problem: 

- if insertIdx == depth()-1 and book full,
insertion may silently drop last level.

No overflow strategy.


## bybit/client.hpp/cpp:

#### 1. Critical lifetime bug: raw `this` in async handlers
Code Fragment
```cpp
resolver_.async_resolve(...,
    beast::bind_front_handler(&Client::on_resolve, this));
```
Problem

- All async handlers capture raw this.
- If Client object is destroyed before completion of async operations:
  - handlers will invoke on a dangling pointer
  - undefined behavior
  - possible crash

This is a critical async lifetime bug.

The class is not derived from std::enable_shared_from_this, yet main() creates it via make_shared.
The lifetime model is inconsistent and unsafe.

Alternatives

- Derive from std::enable_shared_from_this<Client>
- Capture shared_from_this() in all async callbacks
- Use std::bind_front with shared_ptr

Fix

```cpp
class Client : public std::enable_shared_from_this<Client>
```

Then:
```cpp
auto self = shared_from_this();
resolver_.async_resolve(...,
    [self](auto ec, auto results) {
        self->on_resolve(ec, results);
    });
```

#### 2. Wrong ping implementation (protocol violation)
Code Fragment
```cpp
ws_.async_write(net::buffer(subscribe_msg_), ...);
```

Used in:

```cpp
on_ping_timer()
```

Problem

- This does not send a WebSocket ping frame. It re-sends the subscription message.

This is incorrect per WebSocket protocol.

Proper ping requires:

```cpp
ws_.async_ping(...)
```

Current implementation:

- may re-subscribe repeatedly
- may trigger server errors
- may break connection logic

Alternatives

- Use ws_.async_ping(websocket::ping_data{})

#### 3. No snapshot handling (critical protocol bug)
Code Fragment
```cpp
handleMessage()
```

Only applies deltas.

Problem

Bybit requires:

- Snapshot
- Apply deltas
- Maintain sequence integrity

Current code:

- ignores snapshot messages
- ignores `type` field
- does not validate message type
- applies deltas blindly

This makes orderbook reconstruction incorrect, thus orderbook is useless.

Fix

- Detect snapshot (type == "snapshot")
- Reset book
- Apply snapshot first
- Track update_id

#### 4. Ping iimer never reset properly

Code Fragment
```cpp
ping_timer_(..., boost::asio::chrono::minutes(1))
```

and:

```cpp
ping_timer_.async_wait(...)
```

Problems

- Timer expiry is not updated after firing.
- After first trigger, it will immediately fire again.
- expires_after() is never called again.

This results in:

- tight ping loop
- flooding writes

Fix

Call:

```cpp
ping_timer_.expires_after(std::chrono::minutes(1));
```

before each async_wait.

#### 5. No sequence number handling
Problem

- Bybit sends sequence numbers.

Current implementation:

- does not track sequence
- does not detect gaps
- does not resync

This leads to silent book corruption.

Alternatives

- Store last sequence id
- Validate monotonicity
- Resubscribe on gap

#### 6. Floating point parsing for price/amount

Code Fragment
```cpp
double px = std::stod(...)
double amt = std::stod(...)
```

Problem

- Allocations inside std::stod
- Slow
- Precision errors
- Not deterministic

Low latency systems must use fixed-point integers.

Fix

- Parse into int64_t
- Use from_chars
- Scale externally

#### 7. JSON parsing is heavy and allocating
Code Fragment
```cpp
auto js = json::parse(message);
```
Problem

nlohmann::json:
- Allocates heavily
- Uses dynamic polymorphism
- Not suitable for low-latency infra
- Parses entire JSON tree

Bybit supports SBE (https://bybit-exchange.github.io/docs/v5/sbe/bbo/sbe-bbo). SBE is more efficient than JSON 
because it uses a fixed-position binary layout that allows for direct memory mapping and zero-copy access, 
eliminating the heavy CPU overhead of text parsing and string manipulation.

But even JSON should be parsed in more effective way.

Fix

- Manual parsing
- or switch to SBE processing 

#### 8. Full message copy in handleMessage
Code Fragment
```cpp
void handleMessage(std::string message)
```

Called as:

```cpp
std::string message = beast::buffers_to_string(buffer_.data());
handleMessage(message);
```

Problem

- buffers_to_string allocates
- then message is copied into function parameter
- double allocation

Alternatives

- std::string_view
- Pass by const reference
- Parse directly from buffer

Fix:

```cpp
void handleMessage(std::string_view message)
```

#### 9. buffer_ is never consumed
Code Fragment
```cpp
std::string message = beast::buffers_to_string(buffer_.data());
```

Problem

After reading:

- buffer is not cleared
- data accumulates
- future reads append

This leads to:

- repeated parsing of old data
- memory growth
- incorrect message boundaries

Fix

After processing need to call consume function:

```cpp
buffer_.consume(buffer_.size());
```

#### 10. Hardcoded depth via macro
Code Fragment
```cpp
Book<BYBIT_DEPTH> book_;
```

Problem

- Compile-time macro constant:
- inflexible
- hard to test
- tightly coupled

Should be template or runtime configurable.

#### 11. Manual new for Bookbuilder
Code Fragment
```cpp
builder_ = new Bookbuilder(&book_);
```
Problem

- Manual new is not recommended because it lacks RAII, risking memory leaks, and involves expensive heap 
allocations that introduce significant latency compared to stack or pre-allocated memory.
- No ownership clarity
- Exception unsafe
- Unnecessary dynamic allocation.

Alternatives

- Store by value
- Store as unique_ptr
- Store as member object

Better to fix like this:
```cpp
Bookbuilder builder_{book_};
```

Anfd remove destructor entirely.

#### 12. Destructor does nothing meaningful
Code Fragment
```cpp
Client::~Client()
{
    delete builder_;
}
```
Problem

- Async operations may still be active
- No websocket close
- No timer cancel
- No strand synchronization
- Improper shutdown.

#### 13. topic_ class field is redundant
Code Fragment
```cpp
if (js["topic"] != topic_)
```
Problem

If subscribing to only one topic:

- This check is unnecessary
- Adds overhead
- No support for multiple topics anyway

#### 14. No error handling for JSON parse
Code Fragment
```cpp
auto js = json::parse(message);
```
Problem

- parse() throws exceptions and there is no catch for it.

May crash application on malformed message.

#### 15. No rate limiting/backpressure handling
Problem

- Async read immediately reissued
- No flow control
- No handling of message bursts

This may cause memory pressure.

#### 16. Wrong Side mapping

Code Fragment
```cpp
for (auto& kv: js["data"]["a"])
    builder_->applyDelta(Side::Buy, ...)

for (auto& kv: js["data"]["b"])
    builder_->applyDelta(Side::Sell, ...)
```

Bybit documentation declares the following:

- "a" = asks
- "b" = bids

Mapping appears reversed. This violates the book invariants.

Critical correctness bug.

#### 17. Printing uses level(0) without checking empty
Code Fragment
```cpp
book_.level(Side::Buy, 0).px
```
Problem

- If book not initialized, px may be NaN
- undefined logical output
- No guard against empty book.

#### 18. No correct shutdown on message limit
Code Fragment
```cpp
num_messages_--;
if (num_messages_ > 0)
```

Problem

If `num_messages_` negative initially:

- no validation
- infinite loop possible

#### 19. No strand protection for Book access

Although resolver and ws use strands,
book_ and builder_ not protected explicitly.

Assumes single-threaded context, but it's not documented.

#### 20. SSL_set_tlsext_host_name error handling
Code Fragment
```cpp
if (!SSL_set_tlsext_host_name(...))
```

Just prints error and returns.

The code fails to perform a proper shutdown or cleanup sequence after a TLS handshake error, causing a
resource leak and leaving the connection in an inconsistent state instead of explicitly terminating the socket 
and notifying the peer.

#### 21. std::format syntax error
Code Fragment
```cpp
subscribe_msg_ = std::format(R"({"op": "subscribe", "args": ["{}"]})", topic_);
```

In std::format, double curly braces {{ and }} are required to escape them in a raw string literal, 
as single braces are interpreted as replacement fields for the formatting arguments.

## main.cpp:
#### 1. Wrong main Signature
Code Fragment
```cpp
void main(int argc, char** argv)
```
Problem

According to the C++ standard, main must return int. Using void main is non-standard and results in undefined behavior.
Some compilers accept it as an extension, but this is not portable and not acceptable in production systems.

Fix:

- int main(int argc, char** argv)
- int main(int argc, char* argv[])

#### 2. No command line argument validation
Code Fragment
```cpp
int messages = std::stoi(argv[1]);
```
Problem

- No check for argc < 2 → UB if no argument is provided
- std::stoi may throw std::invalid_argument or std::out_of_range
- Negative values not validated
- Extremely large values not validated
- No usage/help message

This makes the program crash-prone.

Fix:

- Check argc
- Use std::from_chars (C++17+) for non-throwing parsing
- Validate numeric range
- Provide usage message


#### 3. Global net::io_context
Code Fragment
```cpp
net::io_context ioc;
```
Problem

- Global state
- Lifetime not explicitly controlled
- Harder to test
- Harder to reuse
- Not thread-safe by design in global form
- Violates RAII design principles
- Makes signal handler tightly coupled

Global event loops are strongly not recommended.

Fix

- Move to local scope in main

#### 4. Unsafe signal handling
Code Fragment
```cpp
void signalHandler(int signum)
{
    ioc.stop();
}
```

Problems

- ioc.stop() is not async-signal-safe.
- calling non-async-signal-safe functions inside a signal handler leads to undefined behavior.
- signal() is legacy API.
- Not handling other signals (SIGTERM).
- No thread-safety guarantees.

This is correctness issue.

Alternatives

- Use boost::asio::signal_set
- Use std::atomic_flag with polling
- Use sigaction

Fix
```cpp
net::signal_set signals(ioc, SIGINT, SIGTERM);
signals.async_wait([&](auto, auto){ ioc.stop(); });
```

This keeps everything inside the event loop safely.

#### 5. SSL verification disabled
Code Fragment
```cpp
ctx.set_verify_mode(ssl::verify_none);
```
Problem

- Completely disables TLS verification
- Vulnerable to MITM attacks
- Unacceptable for financial exchange connectivity
- Production exchange APIs require certificate validation

Fix

```cpp
ctx.set_default_verify_paths();
ctx.set_verify_mode(ssl::verify_peer);
```

Also need to enable hostname verification.

#### ️6. No exception handling
Code Fragment
```cpp
std::make_shared<bybit::Client>(ioc, ctx, messages)->run();
ioc.run();
```
Problems

- Any exception in constructor
- Any exception during run()
- Any exception inside event loop

crashes application silently.

For good projects, clean shutdown + logging is mandatory.

Fix:

- Wrap main body in try-catch
- Catch std::exception
- Log properly

#### 7.️ No work guard for io_context
Code Fragment
```cpp
ioc.run();
```
Problem

- If no pending work exists when run() is called, run() may exit immediately.
- There might be a race between scheduling async operations and calling ioc.run().

Need to ensure async ops are posted before run

Fix
```cpp
auto work = net::make_work_guard(ioc);
```

Release it when shutdown needed.

#### 8. Temporary shared_ptr lifetime semantics
Code Fragment
std::make_shared<bybit::Client>(ioc, ctx, messages)->run();
Problem

- The shared pointer is not stored anywhere.
- The object may be destroyed preliminary.
- Suspicious ownership model.

Alternatives

- Store shared_ptr in local variable
- Explicit lifetime management

Fix
```cpp
auto client = std::make_shared<bybit::Client>(ioc, ctx, messages);
client->run();
```

#### 9. No explicit return code
Code Fragment
```cpp
void main(...) {...}
```

Even after fixing return type, no explicit return value.

Problem

- Implicit success even in failure case.

Fix

Return appropriate exit codes:

- 0 -> success
- 1 -> bad arguments
- 2 -> runtime failure

#### 10. Hardcoded TLS version
Code Fragment
```cpp
ssl::context ctx{ssl::context::tlsv12_client};
```
Problem

Hardcoding TLS 1.2:

- TLS 1.3 exists
- Could be deprecated
- Limits forward compatibility

Fix
```cpp
ssl::context ctx{ssl::context::tls_client};
```

#### 11. Missing includes
Code Fragment
```cpp
#include <unistd.h>
```
Problem

- POSIX specific
- Non-portable
- Not required here
- signal() needs <csignal>, not <unistd.h>

Fix

Replace with:

```cpp
#include <csignal>
```

#### 12. No logging strategy

The app:

- Does not log startup
- Does not log shutdown
- Does not log errors

It's critical at least for debug.

#### 13. No configuration abstraction

Hardcoded:

- TLS settings
- Possibly endpoint (in other file)
- No config layer

Configuration should not be hardcoded.

#### 14. No proper shutdown flow

Signal handler calls ioc.stop() directly.

Proper shutdown requires:

- Cancel websocket
- Flush buffers
- Send close frame
- Stop event loop

#### 15. No thread model definition

Is io_context single-threaded? Multi-threaded? No executor policy defined.

Explicit thread model and executor policy are critical to prevent non-deterministic latency spikes caused by
context switching, lock contention, and unpredictable task scheduling within the io_context

## constants.hpp

#### 1. Use of const char* instead of modern types
Code Fragment
```cpp
   constexpr const char * const BYBIT_HOST = "stream.bybit.com";
   constexpr const char * const BYBIT_PORT = "443";
```

Problem

- Using const char* for compile-time string constants is outdated C-style practice.

Issues:

- Pointer type instead of value type
- Less safe and less expressive
- No size information
- Can decay unintentionally
- Inconsistent with std::string_view used below

In modern C++ std::string_view is the idiomatic zero-overhead choice for string literals.

Fix

```cpp
constexpr std::string_view
```

#### 2. Hardcoded exchange configuration
Code Fragment
```cpp
constexpr int BYBIT_DEPTH = 200;
```
Problem

- Depth is hardcoded at compile-time.

In real production systems:

- Depth may differ per environment
- Exchanges may change allowed depth
- Testing different depths requires recompilation
- This reduces flexibility and scalability.

Alternatives

- CLI parameter
- Config file
- Environment variable

## conan.txt/CMakeFile.txt:

#### 1. Missing OpenSSL dependency
Code Fragment
```
   [requires]
   boost/1.86.0
   nlohmann_json/3.12.0
```
   Problem

Project uses:

```cpp
#include <boost/asio/ssl.hpp>
```

But OpenSSL is not explicitly required.
Need to add `openssl/3.2.1` to requires section. 

#### 2. No version pinning strategy

Boost 1.86.0 is pinned, but no lockfile provided, so it might be reproducibility risk.

It's better to provide conan.lock

#### 3. Cmake C++23 not enforced
Code Fragment
```cmake
set(CMAKE_CXX_STANDARD 23)
```
Problem

This does not enforce standard. Compiler may fallback. Better to do the following:
```cmake
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
```

#### 4. Use of GLOB_RECURSE
Fragment
```cmake
file(GLOB_RECURSE SRC *.cpp)
```
Problem

- CMake does not auto-regenerate when new files added.

This is explicitly discouraged by CMake docs. It's better to list files explicitly 

#### 5. Incorrect linking
Code Fragment
```cmake
target_link_libraries(${PROJECT_NAME}
boost::boost
nlohmann_json::nlohmann_json
)
```

Problem

- boost::boost is header-only target.

But Asio/SSL require linking:

- Boost::system
- OpenSSL::SSL

Currently incomplete linking.

## other
#### 1. No README.md

Problem:

- No build instructions
- No architecture explanation
- No exchange protocol description
- No known limitations

#### 2. No tests

No:

- Orderbook consistency tests
- Snapshot/delta ordering tests
- JSON parsing tests
- Sequence handling tests

#### 3. No static analysis

Missing:

- clang-tidy
- clang-format
- cppcheck

#### 4. No logging framework

Problem: 
- Uses raw std::cerr.
- Errors only logged. No retry strategy/reconnect logic/backoff

Missing:

- Structured logging
- Log levels
- Timestamped logs
- Performance metrics

#### 5. No abstraction boundary

Client tightly coupled to:

- Bybit protocol
- JSON format
- Bookbuilder
- Printing logic

Not extensible to:

- Multiple symbols
- Multiple exchanges
- Replay mode
