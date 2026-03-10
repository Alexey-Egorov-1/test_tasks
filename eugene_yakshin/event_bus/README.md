# Event Bus Library

See source code comments for design decisions and tradeoffs.

## Building

Requires C++23 compiler with a decent STD library support.
I assumed that the code runs in an environment that doesn't restrict the compiler choice (like half-ass Apple LLVM only).

### Build and run tests:

Main cpp file is event_bus/tests/test_main.cpp

```bash
clang++ -std=c++23 -stdlib=libc++ -pthread -Wall -Wextra -I. test_main.cpp -o test_event_bus
./test_event_bus
```

### Thread safety testing with TSan:

```bash
clang++ -std=c++23 -stdlib=libc++ -pthread -fsanitize=thread -g -O1 test_main.cpp -o test_tsan
./test_tsan
```