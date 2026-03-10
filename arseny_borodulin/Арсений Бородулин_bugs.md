## src/book.hpp

- line 8: missing semicolon after enum Side definition
- line 14: inconsistent use of list initialization (braces vs no braces)
- line 26: comparing double with NaN using == is incorrect (NaN != NaN); use std::isnan(px)
- line 74: C-style cast instead of C++ cast operators; use reinterpret_cast<char*>

## src/main.cpp

- line 5: io_context declared as global variable
- line 12: main function returns void instead of int; change to int main and add return 0
- line 15: no argc check before accessing argv[1], will segfault if no arguments provided
- line 15: std::stoi() can throw exception on invalid argument; add try-catch block
- line 20: shared_ptr from make_shared is immediately lost, potential use-after-free; store shared_ptr in variable

## src/bybit/constants.hpp

- line 6: constexpr std::string_view in header may cause linking issues; use inline constexpr or const char*

## src/bybit/bookbuilder.hpp

- lines 25-26: comparing doubles with == is incorrect due to floating point errors; use epsilon comparison

## src/bybit/bookbuilder.cpp

- line 20: infinite loop - idx is size_t (unsigned) but condition is idx >= 0 which is always true; use int type or change loop logic

## src/bybit/client.hpp

- lines 45-54: member declaration order doesn't match initialization order in constructor
- line 54: using raw pointer for builder_ instead of smart pointer; use std::unique_ptr<Bookbuilder>

## src/bybit/client.cpp

- line 19: ping timer set to 1 minute but Bybit requires ping every 20 seconds; change to chrono::seconds(20)
- line 24: using new for builder_ allocation; use std::unique_ptr or std::make_unique
- line 72: extra whitespace
- line 125: on_ping_timer sends subscribe_msg_ instead of ping message; send {"op":"ping"}
- line 136: ping_timer_ is not restarted with new timeout after on_write_ping; add ping_timer_.expires_after(...)
- line 149: buffer_ is not cleared after reading, data accumulates; add buffer_.consume(buffer_.size())
- line 172: json::parse() can throw exception on invalid JSON; add try-catch block
- lines 172-188: no exception handling for JSON parsing
- lines 173-176: no checks for existence of "topic" field before access
- lines 178, 184: no checks for existence of "data", "a", "b" fields before access; add js.contains() checks
- lines 181, 187: sides are swapped - "a" is asks (Sell) but code uses Side::Buy, "b" is bids (Buy) but code uses Side::Sell
- handleMessage function: no handling of message type (snapshot vs delta), first message should clear the book; check type field
- handleMessage function: no validation of update ID sequence

## src/CMakeLists.txt

- line 1: using GLOB_RECURSE, CMake won't rebuild when new files are added; explicitly list source files

## arch issues

- no logging system for debugging and monitoring; add logging framework like spdlog, but make it in another thread (dont waste latency because of logs)
