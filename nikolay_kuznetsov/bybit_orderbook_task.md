# Bybit Code Review

## main.cpp

1. `void main` is not allowed in standard C++  
   https://en.cppreference.com/w/cpp/language/main_function.html

2. A temporary `std::shared_ptr` is created and immediately destroyed after `run()`, which break async lifetime guarantees.

3. Message counter uses `int`; prefer an unsigned type such as `size_t`.

---

## book.hpp

1. Prefer `enum class` over plain `enum`  
   https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#s-enum

2. In `PriceLevel`, make fields private and provide getters/setters to maintain the invariant that `px` and `amt` change together.

3. `px == NaN` does not work; use `std::isnan`.

4. Loops in `Book::clear` use `int`; prefer `size_t`.

5. Provide a const overload for the `level` accessor.

6. `shuffleLevels` uses C-style cast and `memmove`; prefer safer algorithms (`std::move`, `std::move_backward`). Current implementation risks memory corruption.

7. Naming style is inconsistent (`bidLevelsArr`, `askLevelsArr` and etc). Prefer snake_case and trailing underscore for members (`bid_levels_arr_`).

---

## constants

1. Missing include for `<string_view>`.

2. `BYBIT_DEPTH` should be `size_t`.

3. Different string constant types are mixed; prefer consistent usage such as `inline constexpr std::string_view`.

---

## client.hpp

1. Unused alias: `namespace http = beast::http;`.

2. `using namespace boost::asio::ip;` is bad practice in headers  
   https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#rs-inline

3. `on_error` receives a string type; prefer `std::string_view`.

4. `builder_` is a raw pointer; prefer smart pointer.

---

## client.cpp

1. Magic number used for `ping_timer_`; also larger than Bybit recommended  20s.

2. Topic format construction should be moved to constants.

3. JSON structure handling could be centralized; consider schema/constants for validation and parsing.

4. In `run`, allow choosing IPv4 vs IPv6 explicitly will b enice.

5. Magic numbers appear in multiple async handlers (`on_resolve`, etc.).

6. Ping message must follow Bybit specification, not reuse subscribe payload.

7. After reading data, buffer must be consumed, otherwise it accumulates all messages.

8. `on_read` should wrap `handleMessage` in try/catch since parsing may throw.

9. Prefer pre-decrement pattern (`if (--num_messages_)`).

10. For graceful shutdown, cancel timers (`ping_timer_.cancel`).

11. Avoid copying `std::string` in `handleMessage`; prefer `std::string_view`.

12. Two lookups are performed on JSON (`contains` + `operator[]`); prefer single lookup via iterator.

13. Prefer `const auto&` in loops.

14. Avoid direct double comparison (`amt == 0`); consider epsilon.

---

## bookbuilder.hpp

1. `BookBuilder` could be templated on book depth.

2. Double comparisons are performed without epsilon.

3. Uses raw pointers; prefer smart pointers.

4. `clear` can be defined inline in the header.

---

## bookbuilder.cpp

1. Unused include `<cmath>`.

2. `insertIdx` naming inconsistent (camelCase, in project snake_case).

3. `insertIdx` uses `int`; prefer `size_t`.

4. Potential infinite loop in insertion logic.

---

## CMakeLists.txt

1. OpenSSL library is missing (also add to Conan configuration).

2. Add baseline compiler flags will be nice (`-Wall -Wextra`, etc.).

3. Global `include_directories` is used; prefer `target_include_directories`.
