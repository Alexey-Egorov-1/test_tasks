# Bybit Orderbook Implementation - Bug Fixes Summary

## Fix 1: Build
First I started with trying to build. I installed dependencies with Conan.
### Fix 1.1 Add Openssl to conanfile.txt + Cmake.
### Fix 1.2 Incorrect type of main
**File:** `src/main.cpp`

**Problem:**
Main type was void, changed to int.

**Root Cause:**
```cpp
int main(int argc, char** argv)
```

### Fix 1.3 `src/bybit/client.cpp`
- Replaced `std::format()` with string concatenation (compatibility)
- Removed unused `#include <format>` header

After that build was a success. Maybe I have forgotten something,
because I have created git to track changes, after first successful build.

***All fixes after that, are in order of discovery, with runtime error, debug or if I saw incorrect logic.***

---

## Fix 2: Concatenated JSON Objects
**File:** `src/bybit/client.cpp`

**Problem:**
```
parse error at line 1, column 8558: syntax error while parsing value - unexpected '{'
```
- Bybit sends multiple JSON objects concatenated in a single WebSocket message
- nlohmann/json parser expects a single JSON value

**Root Cause:**
Bybit WebSocket sends: `{...JSON1...}{...JSON2...}` in one frame

**Fix:**
Implemented manual JSON object splitting:
1. Count braces `{` and `}` to find object boundaries
2. Handle string escaping and quotes correctly
3. Extract and parse each JSON object individually
4. Process all objects in the message

---

## Fix 3: Missing Buffer Cleanup
**File:** `src/bybit/client.cpp`

**Problem:**
- WebSocket buffer wasn't cleared after reading
- Could cause data corruption on subsequent reads

**Fix:**
```cpp
buffer_.consume(buffer_.size());  // Clear buffer after reading
```

---

## Fix 4: NaN Comparison Bug in `empty()` Check
**File:** `src/book.hpp`

**Problem:**
- Orderbook levels initialized with NaN were never detected as "empty"
- All delta updates were skipped because empty level detection failed

**Root Cause:**
```cpp
return px == std::numeric_limits<double>::quiet_NaN();
```
NaN is never equal to itself by IEEE 754 standard, so this comparison always returned `false`.

**Fix:**
```cpp
// CORRECT: Use std::isnan() to detect NaN
return std::isnan(px);
```
- Added `#include <cmath>` for `std::isnan()`
- Now properly detects empty price levels

---

## Fix 5: Reversed Buy/Sell Mapping
**File:** `src/bybit/client.cpp`

**Problem:**
- Bids ("b") were mapped to `Side::Sell`
- Asks ("a") were mapped to `Side::Buy`
- Orderbook had buy/sell sides completely backwards

**Root Cause:**
Misunderstanding of Bybit's JSON format:
- `"b"` = bids = buy orders (prices people want to **buy** at)
- `"a"` = asks = sell orders (prices people want to **sell** at)

**Fix:**
```cpp
// CORRECT mapping:
js["data"]["b"] → Side::Buy   // bids are buy orders
js["data"]["a"] → Side::Sell  // asks are sell orders
```

---

## Fix 6: Snapshot vs Delta Handling
**Files:** `src/bybit/bookbuilder.hpp`, `src/bybit/bookbuilder.cpp`, `src/bybit/client.cpp`

**Problem:**
- Code didn't distinguish between `"type":"snapshot"` and `"type":"delta"`
- Snapshots were processed as deltas, which failed on empty orderbook
- First message (snapshot) was being skipped

**Root Cause:**
Per Bybit documentation:
- **Snapshot:** Initial full orderbook state (or reset) → replace entire book
- **Delta:** Incremental updates → insert/update/delete individual levels

**Fix:**

**Added `applySnapshot()` method:**
```cpp
void Bookbuilder::applySnapshot(Side side, const std::vector<std::pair<double, double>>& levels)
```
- Bulk-loads pre-sorted data from Bybit
- Much more efficient than inserting levels one-by-one

**Updated message handling:**
```cpp
if (msg_type == "snapshot") {
    builder_->clear();           // Reset book
    builder_->applySnapshot();   // Bulk load
} else if (msg_type == "delta") {
    builder_->applyDelta();      // Update individual levels
}
```

---

## Minor Fixes

### `src/main.cpp`
- Made `ioc` context pointer for proper signal handling
- Added argument validation
- Better client lifecycle management, client object was not saved on return -> destroyed immediately

### `src/book.hpp`
- Added `#pragma once` guard
- Fixed C-style cast issue in `shuffleLevels()`: Changed `(char*)` to `reinterpret_cast<char*>()`

---

***After main business logic worked correctly, I run app several times. I noticed that some runs have less std::print,
than number of messages passed as an arg. After debug log, as I suspected, I saw that it was subscription confirmation message.
To immediately process data without confirmation is a best practice, so I just leave a log for non update messages.***

```
 Content: {"conn_id":"d4anht97jutn7ari9k2g-4yhqf","op":"subscribe","req_id":"","ret_msg":"","success":true}
```

***Then though at first glance everything worked, I gave a more detailed look to Client code.***

## Fix 7: WebSocket Connection Issues
**Files:** `src/bybit/client.hpp`, `src/bybit/client.cpp`

### 7.1: Fixed Ping Timer Message
**Problem:**
- Timer sent `subscribe_msg_` instead of proper ping message
- Would confuse the server and cause connection issues

**Fix:**
```cpp
// Added ping_msg_ member variable
std::string ping_msg_ = R"({"op": "ping"})";

// Fixed on_ping_timer to send correct message
ws_.async_write(net::buffer(ping_msg_), ...);  // Was: subscribe_msg_
```

### 7.2: Fixed Ping Interval
**Problem:**
- Ping interval set to 1 minute, but Bybit requires pings every 20-30 seconds
- Would cause disconnection on long-running connections

**Fix:**
```cpp
// Changed from 1 minute to 20 seconds
ping_timer_(net::make_strand(ioc), boost::asio::chrono::seconds(20))
// Was: boost::asio::chrono::minutes(1)
```

### 7.3: Fixed Timer Cancellation Handling
**Problem:**
- During shutdown, cancelled timers and ping write operations were reported as errors
- Cluttered logs with false error messages like "write_ping: Operation canceled"

**Fix:**
Applied to both `on_ping_timer` and `on_write_ping`:
```cpp
void Client::on_ping_timer(beast::error_code ec) {
    if (ec) {
        if (ec == net::error::operation_aborted) {
            return;  // Normal cancellation during shutdown
        }
        return on_error(ec, "ping_timer");
    }
    // ... rest of function
}
```

### 7.4: Modernized Memory Management
**Problem:**
- Used raw `new`/`delete` for `Bookbuilder*`
- Risk of memory leaks if exceptions thrown

**Fix:**
```cpp
// Changed from raw pointer to unique_ptr
std::unique_ptr<Bookbuilder> builder_;  // Was: Bookbuilder* builder_;

// Constructor
builder_ = std::make_unique<Bookbuilder>(&book_);  // Was: new Bookbuilder(...)

// Destructor
Client::~Client() = default;  // Was: { delete builder_; }
```

### 7.5: Added SSL Certificate Verification
**Problem:**
Certificates might not be validated properly

**Fix:**
```cpp
ctx.load_verify_file("/opt/homebrew/etc/openssl@3/cert.pem"); // This is path on my machine.
// On different machine needs to be setup with another path or use default one.
ctx.set_verify_mode(ssl::verify_peer);
```

### 7.6: Fixed Ping Timer Rescheduling
**Problem:**
- Ping timer was constructed with initial duration but never rescheduled after firing
- After first ping at 20 seconds, timer wouldn't fire again
- Connection would timeout after 30+ seconds of inactivity

**Root Cause:**
Timer's expiry time must be reset before each `async_wait()` call, not just once in constructor.

**Fix:**
```cpp
// In on_write_subscribe() and on_write_ping():
ping_timer_.expires_after(boost::asio::chrono::seconds(20));
ping_timer_.async_wait(beast::bind_front_handler(&Client::on_ping_timer, this));
```

---

## Fix 8: Infinite Loop in `applyDelta`
**File:** `src/bybit/bookbuilder.cpp`

**Problem:**
- Loop counter `idx` was of type `size_t` (unsigned integer)
- When `idx` reaches 0 and decrements, it wraps around to `SIZE_MAX` (e.g., 18446744073709551615)
- This causes an infinite loop and program hang

**Root Cause:**
```cpp
for (auto idx = book->depth() - 1; idx >= 0; idx--) {
    // idx is size_t (unsigned), so idx >= 0 is always true!
```

**Fix:**
```cpp
for (auto idx = static_cast<int>(book->depth()) - 1; idx >= 0; idx--) {
```
Now uses signed integer that can properly go negative and terminate the loop.

---

## Fix 9: Floating Point Equality Comparison
**File:** `src/bybit/bookbuilder.hpp`

**Problem:**
- Direct comparison of doubles using `==` is unreliable due to floating-point precision
- Could cause price level matching to fail in edge cases
- Industry best practice is to use epsilon-based comparison

**Root Cause:**
```cpp
} else if (left == right) {  // Exact equality unreliable for doubles
    return 0;
```

**Fix:**
```cpp
static inline int pxCmp(double left, double right)
{
    // Use epsilon comparison for floating point numbers
    constexpr double epsilon = 1e-9;
    double diff = left - right;

    if (diff > epsilon) {
        return 1;
    } else if (diff < -epsilon) {
        return -1;
    } else {
        return 0;  // Within epsilon tolerance
    }
}
```

---

## Fix 10: Missing Exception Handling for `std::stod`
**File:** `src/bybit/client.cpp`

**Problem:**
- `std::stod()` can throw `std::invalid_argument` or `std::out_of_range`
- Only catching `json::exception` would miss these errors
- Could cause uncaught exceptions and program crash if Bybit sends malformed numeric data

**Fix:**
```cpp
} catch (const json::exception& e) {
    std::cerr << "JSON parse error: " << e.what() << "\n";
    break;
} catch (const std::invalid_argument& e) {
    std::cerr << "Invalid number format in message: " << e.what() << "\n";
    break;
} catch (const std::out_of_range& e) {
    std::cerr << "Number out of range in message: " << e.what() << "\n";
    break;
}
```

---

## Fix 11: Inefficient String Parameter Passing
**File:** `src/bybit/client.cpp`

**Problem:**
- `handleMessage()` took string by value, causing unnecessary copy
- Large WebSocket messages (can be several KB) would be copied entirely
- Performance overhead on every message

**Fix:**
```cpp
void Client::handleMessage(const std::string& message)  // Was: std::string message
```

---

## Summary of Impact

| Fix | Severity | Impact |
|-----|----------|--------|
| NaN comparison | **Critical** | Orderbook couldn't update at all |
| Buy/Sell mapping | **Critical** | Completely inverted orderbook |
| Concatenated JSON | **Critical** | Parser crashed on most messages |
| Snapshot handling | **Critical** | Orderbook never initialized |
| Infinite loop in applyDelta | **Critical** | Program hangs indefinitely |
| Ping timer rescheduling | **Critical** | Connections timeout after 30s |
| Ping timer message | **Critical** | Would break long-running connections |
| Buffer cleanup | **High** | Potential data corruption |
| Ping interval | **High** | Connections timeout after 30s |
| Floating point comparison | **Medium** | Price matching could fail |
| Missing exception handling | **Medium** | Uncaught exceptions on bad data |
| String copy overhead | **Low** | Performance degradation |
| Timer cancellation | **Low** | False error messages |
| Memory management | **Medium** | Potential memory leaks |
| SSL verification | **Medium** | Security vulnerability |
| C-style cast | **Low** | Code quality issue |

**Total: 16 fixes across ~450 lines of code**

The orderbook now:
- Initializes correctly from snapshots
- Applies delta updates properly without hanging
- Maintains correct bid/ask sides
- Handles Bybit's WebSocket message format
- Maintains stable long-running connections with proper ping/pong
- Uses modern C++ memory management and best practices
- Properly verifies SSL certificates
- Handles malformed data gracefully with comprehensive error handling
- Uses epsilon-based floating point comparisons
- Efficient parameter passing without unnecessary copies