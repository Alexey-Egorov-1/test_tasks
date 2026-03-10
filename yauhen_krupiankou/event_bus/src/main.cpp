#include <atomic>
#include <print>
#include <stop_token>
#include <string>
#include <thread>

#include "EventBus.h"
#include "EventBusAsync.h"

struct Foo {
    int i = 0;
};

struct Bar {
    Bar() = default;
    explicit Bar(double val)
        : d(val)
    {
    }
    Bar(const Bar& other) = delete;
    Bar& operator=(const Bar& other) = delete;
    Bar(Bar&& other) noexcept = default;
    Bar& operator=(Bar&& other) noexcept = default;

    double d = 0.0;
};

struct Baz {
    std::string s;
};

struct OverloadedCallback {
    void operator()(const Foo& f) const
    {
        std::println("OverloadedCallback::operator()(const Foo &f): {}", f.i);
    }

    void operator()(const Bar& b) const
    {
        std::println("OverloadedCallback::operator()(const Bar &b): {}", b.d);
    }
};

static void fooCallback(const Foo& f)
{
    std::println("fooCallback(const Foo &f): {}", f.i);
}

static void eventBusTest()
{
    EventBus bus;

    bus.publish(Baz { "Never handled" });

    // Free function callback
    bus.subscribe<Foo>(fooCallback).detach();

    // By value
    bus.subscribe<Foo>([](Foo f) {
           std::println("[](Foo f) {}", f.i);
       })
        .detach();

    // Mutable lambda
    bus.subscribe<Foo>([x = 1](const Foo& f) mutable {
           x = 0;
           std::println("[](const Foo &f) mutable {} {}", f.i, x);
       })
        .detach();

    // By const reference
    bus.subscribe<Foo>([](const Foo& f) {
           std::println("[](const Foo &f) {}", f.i);
       })
        .detach();

    // With default argument
    bus.subscribe<Foo>([](const Foo& f, int i = 0) {
           std::println("[](const Foo &f, int i = 0) {} {}", f.i, i);
       })
        .detach();

    // Generic lambda
    bus.subscribe<Foo>([](auto f) {
           std::println("[](auto f) {}", f.i);
       })
        .detach();

    // Overloaded functor
    bus.subscribe<Foo>(OverloadedCallback {}).detach();

    // Reentrant subscription
    bus.subscribe<Foo>([&](const Foo&) {
           bus.subscribe<Foo>([](const Foo& f) {
                  std::println("Reentrant [](const Foo &f) {}", f.i);
              })
               .detach();
       })
        .detach();

    {
        // RAII unsubscription
        auto token = bus.subscribe<Foo>([](const Foo& f) {
            std::println("Never called {}", f.i);
        });
    }

    // Other event type
    bus.subscribe<Bar>([](const Bar& b) {
           std::println("[](const Bar &b) {}", b.d);
       })
        .detach();

    // Overloaded functor for other event type
    bus.subscribe<Bar>(OverloadedCallback {}).detach();

#if 0
    // Non-const callbacks are disallowed
    bus.subscribe<Foo>([](Foo& f) {
        std::println("[](Foo &f) {}", f.i);
    })
     .detach();
#endif

    bus.publish(Foo { 42 });

    const Bar b1 { 3.14 };
    bus.publish(b1);

    const Foo f1 { 13 };
    bus.publish(f1);

    bus.publish(Bar { 2.71 });

    bus.publish(Baz { "Never handled" });
}

static void eventBusAsyncTest()
{
    EventBusAsync bus;

    std::atomic_flag dispatched;

    std::jthread dispatchThread([&bus, &dispatched](std::stop_token stopToken) {
        while (!stopToken.stop_requested()) {
            bus.dispatch(stopToken);
            dispatched.test_and_set();
            dispatched.notify_one();
            std::this_thread::yield();
        }
    });

    bus.publish(Baz { "Never handled" });

    // Free function callback
    bus.subscribe<Foo>(fooCallback).detach();

    // By value
    bus.subscribe<Foo>([](Foo f) {
           std::println("[](Foo f) {}", f.i);
       })
        .detach();

    // Mutable lambda
    bus.subscribe<Foo>([x = 1](const Foo& f) mutable {
           x = 0;
           std::println("[](const Foo &f) mutable {} {}", f.i, x);
       })
        .detach();

    // By const reference
    bus.subscribe<Foo>([](const Foo& f) {
           std::println("[](const Foo &f) {}", f.i);
       })
        .detach();

    // With default argument
    bus.subscribe<Foo>([](const Foo& f, int i = 0) {
           std::println("[](const Foo &f, int i = 0) {} {}", f.i, i);
       })
        .detach();

    // Generic lambda
    bus.subscribe<Foo>([](auto f) {
           std::println("[](auto f) {}", f.i);
       })
        .detach();

    // Overloaded functor
    bus.subscribe<Foo>(OverloadedCallback {}).detach();

    // Reentrant subscription
    bus.subscribe<Foo>([&](const Foo&) {
           bus.subscribe<Foo>([](const Foo& f) {
                  std::println("Reentrant [](const Foo &f) {}", f.i);
              })
               .detach();
       })
        .detach();

    {
        // RAII unsubscription
        auto token = bus.subscribe<Foo>([](const Foo& f) {
            std::println("Never called {}", f.i);
        });
    }

    // Other event type
    bus.subscribe<Bar>([](const Bar& b) {
           std::println("[](const Bar &b) {}", b.d);
       })
        .detach();

    // Overloaded functor for other event type
    bus.subscribe<Bar>(OverloadedCallback {}).detach();

#if 0
    // Non-const callbacks are disallowed
    bus.subscribe<Foo>([](Foo& f) {
        std::println("[](Foo &f) {}", f.i);
    })
     .detach();
#endif

    bus.publish(Foo { 42 });

#if 0
    // Not copyable lvalues are not supported
    Bar b1 { 3.14 };
    bus.publish(b1);
#endif

    dispatched.clear();
    dispatched.wait(false);

    const Foo f1 { 13 };
    bus.publish(f1);

    bus.publish(Bar { 2.71 });

    bus.publish(Baz { "Never handled" });

    dispatched.clear();
    dispatched.wait(false);
}

int main()
{
    eventBusTest();
    std::println("-----");
    eventBusAsyncTest();

    return 0;
}
