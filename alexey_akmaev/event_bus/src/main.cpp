#include <thread>
#include <atomic>
#include <chrono>
#include <print>
#include <vector>

#include "include/sync_bus.hpp"
#include "include/async_bus.hpp"

struct Trade {
    double price;
    double qty;
};

struct BookUpdate {
    int level = 0;
    double bid = 0;
    double ask = 0;
    BookUpdate(int l, double b, double a): level(l), bid(b), ask(a) {}
    BookUpdate(const BookUpdate&) = delete;
    BookUpdate& operator=(const BookUpdate&) = delete;
    BookUpdate(BookUpdate&&) = delete;
    BookUpdate& operator=(BookUpdate&&) = delete;
};

#define ASSERT(cond) \
    if (!(cond)) { \
        std::cerr << "Assertion failed: (" << #cond << "), " \
        << "file " << __FILE__ << ", line " << __LINE__ << std::endl; \
        std::abort(); \
    }

void on_trade(const Trade& t) noexcept {
    std::print("t.price={} | t.qty={}\n", t.price, t.qty);
}

void on_book(const BookUpdate& b) noexcept {
    std::print("{}: bid={} | ask={}\n", b.level,  b.bid, b.ask);
}

void test_sync1() noexcept {
    event_bus::SyncBus<Trade, BookUpdate> bus;

    bus.subscribe<Trade>(on_trade);
    bus.subscribe<BookUpdate>(on_book);

    bus.publish(Trade{100.0, 2.0});
    bus.publish(Trade{200.0, 5.5});
    bus.publish(Trade{201.0, 5.5});
    bus.publish(BookUpdate{0, 20.5, 20.7});
    bus.publish(Trade{202.0, 5.5});
    bus.publish(Trade{203.0, 5.5});
}

struct OrderUpdate {
    long id;
    std::string symbol;

    OrderUpdate(long i, std::string s) : id(i), symbol(std::move(s)) {}

    OrderUpdate(const OrderUpdate&) = delete;
    OrderUpdate& operator=(const OrderUpdate&) = delete;

    OrderUpdate(OrderUpdate&&) = default;
    OrderUpdate& operator=(OrderUpdate&&) = default;
};

struct Tick {
    int v;
};

void test_sync_args_scenarios() noexcept {
    event_bus::SyncBus<Trade, OrderUpdate, Tick> bus;

    // Test subscriptions

    // ptr to function
    bus.subscribe<Trade>(&on_trade);
    bus.subscribe<Trade>(on_trade);
    bus.subscribe<Trade>(on_trade);
    bus.subscribe<Trade>(on_trade);
    // bus.subscribe<Trade>(on_trade);  // std::terminate if enabled

    // lambda without capture
    bus.subscribe<Tick>([](const Tick& t) noexcept {
        std::print("[Lambda] Tick: {}\n", t.v);
    });

    // lambda with capture
    std::string prefix = "LOG";
    bus.subscribe<OrderUpdate>([prefix](const OrderUpdate& o) noexcept {
        std::print("[{}] Order: id={}, sym={}\n", prefix, o.id, o.symbol);
    });

    // Test publishes

    // emplace args
    bus.publish<Trade>(100.5, 10.0);

    // lvalue
    Trade t{300.0, 15.0};
    bus.publish(t);
    bus.publish(t);

    // non-copyable type
    bus.publish(OrderUpdate{1, "BTC"}); // CTE if no move ctor
    bus.publish<OrderUpdate>(123, "ETHUSD");

    // rvalue
    OrderUpdate ou{456, "XRPUSD"};
    bus.publish(std::move(ou));

    // publish tick many times
    for(int i=0; i<3; ++i) bus.publish(Tick{i});
}

void test_sync2() {
    event_bus::SyncBus<Trade> bus;

    std::vector<int> order;

    bus.subscribe<Trade>([&](const Trade&) { order.push_back(1); });
    bus.subscribe<Trade>([&](const Trade&) { order.push_back(2); });

    bus.publish<Trade>(1);

    ASSERT(order.size() == 2);
    ASSERT(order[0] == 1);
    ASSERT(order[1] == 2);
}

template<typename Event, typename Bus, typename... Args>
void mandatory_publish(Bus& bus, Args&&... args) {
    while (!bus.template publish<Event>(std::forward<Args>(args)...)) {
        std::this_thread::yield();
    }
}

void test_async1() noexcept {
    event_bus::AsyncBus<Trade, BookUpdate> bus;

    constexpr int total_trades = 5; // (100.5, 200, 201, 202, 203)
    constexpr int total_books = 1100;  // (0..10)
    constexpr int expected_total = total_trades + total_books;

    std::atomic<int> processed_count{0};

    bus.subscribe<Trade>([&](const Trade& t) {
        on_trade(t);
        processed_count.fetch_add(1, std::memory_order_release);
    });

    bus.subscribe<BookUpdate>([&](const BookUpdate& b) {
        on_book(b);
        processed_count.fetch_add(1, std::memory_order_release);
    });

    std::atomic<bool> stop_worker{false};

    std::thread worker([&bus, &stop_worker] {
        while (!stop_worker.load(std::memory_order_acquire)) {
            bus.dispatch();
            std::this_thread::yield();
        }
        bus.dispatch(); // Final drain
    });

    bus.publish<Trade>(100.5, 10.0);
    bus.publish(Trade{200.0, 5.5});
    bus.publish(Trade{201.0, 5.5});

    for (int i = 0; i <= total_books - 1; ++i) {
        // publish may return false if queue is full, so use mandatory publish for tests
        mandatory_publish<BookUpdate>(bus, i, 20.5, 20.7);
    }

    bus.publish(Trade{202.0, 5.5});
    bus.publish(Trade{203.0, 5.5});

    // happens-before
    while (processed_count.load(std::memory_order_acquire) < expected_total) {
        std::this_thread::yield();
    }

    stop_worker.store(true, std::memory_order_release);
    if (worker.joinable()) {
        worker.join();
    }

    std::print("\n[SUCCESS] Processed {}/{} events.\n",
               processed_count.load(), expected_total);
    ASSERT(processed_count.load() == expected_total);
}

void test_async2() noexcept {
    event_bus::AsyncBus<Trade, Tick> bus;

    constexpr int expected_trades = 3;
    std::atomic<int> processed_count{0};
    std::atomic<bool> stop_worker{false};

    bus.subscribe<Trade>([&processed_count](const Trade& t) {
        std::print("[Callback] Processed Trade({:.1f}, {:.1f}) on thread id: {}\n",
                   t.price, t.qty, std::this_thread::get_id());
        processed_count.fetch_add(1, std::memory_order_release);
    });

    std::thread worker([&bus, &stop_worker]() {
        std::print("[Worker] Started on thread id: {}\n", std::this_thread::get_id());

        while (!stop_worker.load(std::memory_order_acquire)) {
            bus.dispatch();
            std::this_thread::yield();
        }

        bus.dispatch();
        std::print("[Worker] Finished.\n");
    });

    std::print("[Main] Publishing from thread id: {}\n", std::this_thread::get_id());

    bus.publish<Trade>(100.0, 1.0);
    bus.publish<Trade>(105.0, 2.0);
    bus.publish<Trade>(115.0, 2.5);

    while (processed_count.load(std::memory_order_acquire) < expected_trades) {
        std::this_thread::yield();
    }

    stop_worker.store(true, std::memory_order_release);
    if (worker.joinable()) {
        worker.join();
    }

    std::print("[Main] Test finished successfully. Processed: {}\n", processed_count.load());
    ASSERT(processed_count.load() == expected_trades);
}

void test_async3() {
    event_bus::AsyncBus<Trade> bus;
    std::atomic<int> count = 0;

    bus.subscribe<Trade>([&](const Trade&) noexcept {
        count.fetch_add(1, std::memory_order_relaxed);
    });

    constexpr int N = 1'000'000;

    std::thread producer([&]{
        for (int i = 0; i < N; ++i)
            while (!bus.publish<Trade>(i)) {}
    });

    std::thread consumer([&]{
        while (count.load() < N)
            bus.dispatch();
    });

    producer.join();
    consumer.join();

    ASSERT(count.load() == N);
}

static int active_objects = 0;

struct HeavyObject {
    std::vector<int> data;
    HeavyObject() : data(1000, 42) { active_objects++; }
    HeavyObject(const HeavyObject& other) : data(other.data) { active_objects++; }
    HeavyObject(HeavyObject&& other) noexcept : data(std::move(other.data)) { active_objects++; }
    ~HeavyObject() { active_objects--; }
};

void test_memory_leak() {
    active_objects = 0;
    {
        event_bus::AsyncBus<Trade> bus;

        HeavyObject heavy;
        bus.subscribe<Trade>([heavy = std::move(heavy)](const Trade&) {
            std::print("Processing trade with heavy object...\n");
        });

        bus.publish<Trade>(100.0, 1.0);
        bus.dispatch();

        std::print("Before bus destruction, active objects: {}\n", active_objects);
    }
    ASSERT(active_objects == 0);
    std::print("No leaks\n");
}

int main()
{
    // Enable necessary test or tests

    test_sync1();
    // test_sync_args_scenarios();
    // test_sync2();
    // test_async1();
    // test_async2();
    // test_async3();
    // test_memory_leak();
}