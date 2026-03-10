#include <chrono>
#include <thread>
#include <atomic>
#include <vector>
#include <algorithm>
#include <cassert>
#include <sstream>

#include "EventBusSync.h"
#include "EventBusAsync.h"
#include "Subscription.h"

// ======================== TEST FRAMEWORK ========================
struct TestStats {
	std::atomic<int> passed{ 0 };
	std::atomic<int> failed{ 0 };
	std::atomic<int> total{ 0 };
};

TestStats g_stats;

#define TEST(name) \
	void test_##name(); \
	struct TestRegistrar_##name { \
		TestRegistrar_##name() { \
			std::cout << "\n=== TEST: " #name " ===\n"; \
			g_stats.total++; \
			try { \
				test_##name(); \
				std::cout << "[PASS] " #name "\n"; \
				++g_stats.passed; \
			} catch (const std::exception& e) { \
				std::cout << "[FAIL] " #name ": " << e.what() << "\n"; \
				++g_stats.failed; \
			} catch (...) { \
				std::cout << "[FAIL] " #name ": unknown exception\n"; \
				++g_stats.failed; \
			} \
		} \
	} g_test_registrar_##name; \
	void test_##name()

#define ASSERT(cond) \
	if (!(cond)) { \
		std::ostringstream oss; \
		oss << "Assertion failed: " #cond " at " << __FILE__ << ":" << __LINE__; \
		throw std::runtime_error(oss.str()); \
	}

#define ASSERT_EQ(a, b) \
	if ((a) != (b)) { \
		std::ostringstream oss; \
		oss << "Assertion failed: " #a " == " #b " (" << (a) << " != " << (b) << ") at " << __FILE__ << ":" << __LINE__; \
		throw std::runtime_error(oss.str()); \
	}

struct TestEvent1 { int value; };
struct TestEvent2 { std::string data; };
struct TestEvent3 { double x, y, z; };

// ======================== EventBusSync TESTS ========================

TEST(sync_basic_subscribe_publish) {
	EventBusSync bus;
	int callbackCount = 0;

	auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		++callbackCount;
		ASSERT_EQ(e.value, 42);
	});

	bus.publish<TestEvent1>({ 42 });
	ASSERT_EQ(callbackCount, 1);

	bus.publish<TestEvent1>({ 42 });
	ASSERT_EQ(callbackCount, 2);
}

TEST(sync_multiple_subscribers_same_event) {
	EventBusSync bus;
	int count1 = 0, count2 = 0, count3 = 0;

	auto sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1& e) { ++count1; });
	auto sub2 = bus.subscribe<TestEvent1>([&](const TestEvent1& e) { ++count2; });
	auto sub3 = bus.subscribe<TestEvent1>([&](const TestEvent1& e) { ++count3; });

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 3);

	bus.publish<TestEvent1>({ 100 });
	ASSERT_EQ(count1, 1);
	ASSERT_EQ(count2, 1);
	ASSERT_EQ(count3, 1);
}

TEST(sync_different_event_types_isolated) {
	EventBusSync bus;
	int count1 = 0, count2 = 0;

	auto sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count1; });
	auto sub2 = bus.subscribe<TestEvent2>([&](const TestEvent2&) { ++count2; });

	bus.publish<TestEvent1>({ 1 });
	ASSERT_EQ(count1, 1);
	ASSERT_EQ(count2, 0);

	bus.publish<TestEvent2>({ "test" });
	ASSERT_EQ(count1, 1);
	ASSERT_EQ(count2, 1);
}

TEST(sync_publish_without_subscribers) {
	EventBusSync bus;
	bus.publish<TestEvent1>({ 42 });
	bus.publish<TestEvent2>({ "empty" });
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
}

TEST(sync_subscription_raii_auto_unsubscribe) {
	EventBusSync bus;
	int count = 0;

	{
		auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });
		bus.publish<TestEvent1>({ 1 });
		ASSERT_EQ(count, 1);
		ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 1);
	}

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
	bus.publish<TestEvent1>({ 2 });
	ASSERT_EQ(count, 1);
}

TEST(sync_subscription_move_semantics) {
	EventBusSync bus;
	int count = 0;

	auto sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 1);

	Subscription sub2 = std::move(sub1);
	bus.publish<TestEvent1>({ 1 });
	ASSERT_EQ(count, 1);

	sub1.unsubscribe();
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 1);

	sub2.unsubscribe();
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
}

TEST(sync_manual_unsubscribe) {
	EventBusSync bus;
	int count = 0;

	auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });
	bus.publish<TestEvent1>({ 1 });
	ASSERT_EQ(count, 1);

	sub.unsubscribe();
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);

	bus.publish<TestEvent1>({ 2 });
	ASSERT_EQ(count, 1); // Should not increment

	sub.unsubscribe();
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
}

TEST(sync_unsubscribe_from_callback) {
	EventBusSync bus;
	int count = 0;
	Subscription sub;

	sub = bus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		count++;
		if (e.value == 1) {
			sub.unsubscribe();
		}
	});

	bus.publish<TestEvent1>({ 1 });
	ASSERT_EQ(count, 1);
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);

	bus.publish<TestEvent1>({ 2 });
	ASSERT_EQ(count, 1);
}

TEST(sync_callback_exception_does_not_crash) {
	EventBusSync bus;
	int count1 = 0, count2 = 0, count3 = 0;

	auto sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count1;
	});

	auto sub2 = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count2;
		throw std::runtime_error("Intentional exception");
	});

	auto sub3 = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count3;
	});

	// Exception in sub2 should not prevent sub3 from being called
	bus.publish<TestEvent1>({ 1 });

	ASSERT_EQ(count1, 1);
	ASSERT_EQ(count2, 1);
	ASSERT_EQ(count3, 1);
}

TEST(sync_recursive_publish) {
	EventBusSync bus;
	int count = 0;

	auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		++count;
		if (e.value < 5) {
			bus.publish<TestEvent1>({ e.value + 1 });
		}
	});

	bus.publish<TestEvent1>({ 0 });

	ASSERT_EQ(count, 6);
}

TEST(sync_concurrent_publish_same_event) {
	EventBusSync bus;
	std::atomic<int> count{ 0 };

	auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count;
	});

	constexpr int NUM_THREADS = 8;
	constexpr int EVENTS_PER_THREAD = 1000;

	std::vector<std::thread> threads;
	for (int i = 0; i < NUM_THREADS; ++i) {
		threads.emplace_back([&]() {
			for (int j = 0; j < EVENTS_PER_THREAD; ++j) {
				bus.publish<TestEvent1>({ j });
			}
		});
	}

	for (auto& t : threads) {
		t.join();
	}

	ASSERT_EQ(count.load(), NUM_THREADS * EVENTS_PER_THREAD);
}

TEST(sync_concurrent_subscribe_unsubscribe) {
	EventBusSync bus;
	std::atomic<bool> stop{ false };
	std::atomic<int> callbackCount{ 0 };

	std::thread sub_unsub_thread([&]() {
		while (!stop.load()) {
			auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
				++callbackCount;
			});
			std::this_thread::sleep_for(std::chrono::microseconds(10));
		}
	});

	std::thread publish_thread([&]() {
		for (int i = 0; i < 100; ++i) {
			bus.publish<TestEvent1>({ i });
			std::this_thread::sleep_for(std::chrono::microseconds(10));
		}
		stop.store(true);
	});

	sub_unsub_thread.join();
	publish_thread.join();

	std::cout << "  Callbacks invoked: " << callbackCount.load() << "\n";
}

TEST(sync_concurrent_subscribe_and_publish) {
	EventBusSync bus;
	std::atomic<int> count{ 0 };
	std::vector<Subscription> subs;
	std::mutex subsMtx;

	constexpr int NUM_THREADS = 4;
	constexpr int OPS_PER_THREAD = 100;

	std::vector<std::thread> threads;

	for (int i = 0; i < NUM_THREADS; ++i) {
		threads.emplace_back([&, i]() {
			for (int j = 0; j < OPS_PER_THREAD; ++j) {
				if (j % 2 == 0) {
					auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
						++count;
					});
					std::lock_guard lock(subsMtx);
					subs.push_back(std::move(sub));
				} else {
					bus.publish<TestEvent1>({ j });
				}
			}
		});
	}

	for (auto& t : threads) {
		t.join();
	}

	std::cout << "  Final subscriber count: " << bus.subscriberCount<TestEvent1>() << "\n";
	std::cout << "  Total callbacks: " << count.load() << "\n";
}

TEST(sync_many_subscribers_performance) {
	EventBusSync bus;
	constexpr int NUM_SUBSCRIBERS = 10000;
	std::atomic<int> count{ 0 };
	std::vector<Subscription> subs;

	auto startSub = std::chrono::high_resolution_clock::now();
	for (int i = 0; i < NUM_SUBSCRIBERS; ++i) {
		subs.push_back(bus.subscribe<TestEvent1>([&](const TestEvent1&) {
			++count;
		}));
	}
	auto endSub = std::chrono::high_resolution_clock::now();

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), NUM_SUBSCRIBERS);

	auto startPub = std::chrono::high_resolution_clock::now();
	bus.publish<TestEvent1>({ 42 });
	auto endPub = std::chrono::high_resolution_clock::now();

	ASSERT_EQ(count.load(), NUM_SUBSCRIBERS);

	double subMs = std::chrono::duration<double, std::milli>(endSub - startSub).count();
	double pubMs = std::chrono::duration<double, std::milli>(endPub - startPub).count();

	std::cout << "  Subscribed " << NUM_SUBSCRIBERS << " handlers in " << subMs << " ms\n";
	std::cout << "  Published to " << NUM_SUBSCRIBERS << " handlers in " << pubMs << " ms\n";
}

TEST(sync_alternating_subscribe_unsubscribe_pattern) {
	EventBusSync bus;
	int count = 0;

	for (int i = 0; i < 100; ++i) {
		auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });
		bus.publish<TestEvent1>({ i });
		ASSERT_EQ(count, i + 1);
		ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 1);
	}

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
	ASSERT_EQ(count, 100);
}

TEST(sync_cross_event_interference) {
	EventBusSync bus;
	int count1 = 0, count2 = 0, count3 = 0;

	auto sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count1; });
	auto sub2 = bus.subscribe<TestEvent2>([&](const TestEvent2&) { ++count2; });
	auto sub3 = bus.subscribe<TestEvent3>([&](const TestEvent3&) { ++count3; });

	bus.publish<TestEvent2>({ "first" });
	bus.publish<TestEvent1>({ 1 });
	bus.publish<TestEvent3>({ 1.0, 2.0, 3.0 });
	bus.publish<TestEvent1>({ 2 });
	bus.publish<TestEvent2>({ "second" });

	ASSERT_EQ(count1, 2);
	ASSERT_EQ(count2, 2);
	ASSERT_EQ(count3, 1);
}

// ======================== EventBusAsync TESTS ========================

TEST(async_basic_enqueue_dispatch) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	int count = 0;

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		++count;
		ASSERT_EQ(e.value, 42);
	});

	bool ok = asyncBus.publish<TestEvent1>({ 42 });
	ASSERT(ok);
	ASSERT_EQ(count, 0); // Should not be dispatched yet

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, 1);
	ASSERT_EQ(count, 1);
}

TEST(async_multiple_events_in_queue) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	std::vector<int> received;

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		received.push_back(e.value);
	});

	for (int i = 0; i < 10; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		ASSERT(ok);
	}

	ASSERT_EQ(received.size(), 0);

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, 10);
	ASSERT_EQ(received.size(), 10);

	for (int i = 0; i < 10; ++i) {
		ASSERT_EQ(received[i], i);
	}
}

TEST(async_queue_overflow_drops_events) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);

	asyncBus.setMaxQueueSize<TestEvent1>(5);

	int enqueued_count = 0;
	int dropped_count = 0;

	for (int i = 0; i < 10; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		if (ok) {
			++enqueued_count;
		} else {
			++dropped_count;
		}
	}

	ASSERT_EQ(enqueued_count, 5);
	ASSERT_EQ(dropped_count, 5);

	std::vector<int> received;
	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		received.push_back(e.value);
	});

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, 5);
	ASSERT_EQ(received.size(), 5);

	for (int i = 0; i < 5; ++i) {
		ASSERT_EQ(received[i], i);
	}
}

TEST(async_dispatch_limited_batch) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	int count = 0;

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });

	for (int i = 0; i < 10; ++i) {
		asyncBus.publish<TestEvent1>({ i });
	}

	size_t dispatched1 = asyncBus.dispatch<TestEvent1>(3);
	ASSERT_EQ(dispatched1, 3);
	ASSERT_EQ(count, 3);

	size_t dispatched2 = asyncBus.dispatch<TestEvent1>(3);
	ASSERT_EQ(dispatched2, 3);
	ASSERT_EQ(count, 6);

	size_t dispatched3 = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched3, 4);
	ASSERT_EQ(count, 10);
}

TEST(async_concurrent_enqueue_from_multiple_threads) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	std::atomic<int> count{ 0 };

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) {
		count++;
	});

	constexpr int NUM_THREADS = 8;
	constexpr int EVENTS_PER_THREAD = 100;

	std::vector<std::thread> threads;
	for (int i = 0; i < NUM_THREADS; ++i) {
		threads.emplace_back([&, i]() {
			for (int j = 0; j < EVENTS_PER_THREAD; ++j) {
				asyncBus.publish<TestEvent1>({ i * 1000 + j });
			}
		});
	}

	for (auto& t : threads) {
		t.join();
	}

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, NUM_THREADS * EVENTS_PER_THREAD);
	ASSERT_EQ(count.load(), NUM_THREADS * EVENTS_PER_THREAD);
}

TEST(async_publish_during_dispatch) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	std::atomic<int> count{ 0 };

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count;
	});

	for (int i = 0; i < 5; ++i) {
		asyncBus.publish<TestEvent1>({ i });
	}

	std::thread dispatch_thread([&]() {
		size_t dispatched = asyncBus.dispatch<TestEvent1>();
		ASSERT_EQ(dispatched, 5);
	});

	std::thread publish_thread([&]() {
		std::this_thread::sleep_for(std::chrono::microseconds(100));
		for (int i = 5; i < 10; ++i) {
			asyncBus.publish<TestEvent1>({ i });
		}
	});

	dispatch_thread.join();
	publish_thread.join();

	size_t dispatched2 = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched2, 5);
	ASSERT_EQ(count.load(), 10);
}

TEST(async_different_event_types_separate_queues) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	int count1 = 0, count2 = 0;

	auto sub1 = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) { count1++; });
	auto sub2 = syncBus.subscribe<TestEvent2>([&](const TestEvent2&) { count2++; });

	asyncBus.publish<TestEvent1>({ 1 });
	asyncBus.publish<TestEvent2>({ "a" });
	asyncBus.publish<TestEvent1>({ 2 });
	asyncBus.publish<TestEvent2>({ "b" });

	size_t dispatched1 = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched1, 2);
	ASSERT_EQ(count1, 2);
	ASSERT_EQ(count2, 0);

	size_t dispatched2 = asyncBus.dispatch<TestEvent2>();
	ASSERT_EQ(dispatched2, 2);
	ASSERT_EQ(count1, 2);
	ASSERT_EQ(count2, 2);
}

TEST(async_no_subscribers_events_are_dropped) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);

	for (int i = 0; i < 10; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		ASSERT(ok);
	}

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, 10);

	int count = 0;
	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) { count++; });

	size_t dispatched2 = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched2, 0);
	ASSERT_EQ(count, 0);
}

TEST(async_dispatch_empty_queue) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);

	size_t dispatched = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(dispatched, 0);
}

TEST(async_stress_test_high_frequency) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	std::atomic<int> count{ 0 };

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) {
		count++;
	});

	asyncBus.setMaxQueueSize<TestEvent1>(10000);

	constexpr int NUM_EVENTS = 50000;
	int dropped = 0;

	auto start = std::chrono::high_resolution_clock::now();

	for (int i = 0; i < NUM_EVENTS; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		if (!ok)
			++dropped;
	}

	auto endEnqueue = std::chrono::high_resolution_clock::now();

	size_t totalDispatched = 0;
	while (true) {
		size_t batch = asyncBus.dispatch<TestEvent1>(1000);
		if (batch == 0)
			break;
		totalDispatched += batch;
	}

	auto endDispatch = std::chrono::high_resolution_clock::now();

	ASSERT_EQ(totalDispatched, NUM_EVENTS - dropped);
	ASSERT_EQ(count.load(), NUM_EVENTS - dropped);

	double enqueueMs = std::chrono::duration<double, std::milli>(endEnqueue - start).count();
	double dispatchMs = std::chrono::duration<double, std::milli>(endDispatch - endEnqueue).count();

	std::cout << "  Enqueued " << NUM_EVENTS << " events in " << enqueueMs << " ms\n";
	std::cout << "  Dispatched " << totalDispatched << " events in " << dispatchMs << " ms\n";
	std::cout << "  Dropped: " << dropped << "\n";
}

// ======================== STRESS & BREAK TESTS ========================

TEST(stress_deep_recursion) {
	EventBusSync bus;
	int depth = 0;
	constexpr int MAX_DEPTH = 1000;

	auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1& e) {
		++depth;
		if (e.value < MAX_DEPTH) {
			bus.publish<TestEvent1>({ e.value + 1 });
		}
	});

	bus.publish<TestEvent1>({ 0 });
	ASSERT_EQ(depth, MAX_DEPTH + 1);
}

TEST(stress_rapid_subscribe_unsubscribe) {
	EventBusSync bus;
	std::atomic<int> count{ 0 };

	constexpr int ITERATIONS = 10000;

	for (int i = 0; i < ITERATIONS; ++i) {
		auto sub = bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });
		if (i % 2 == 0) {
			bus.publish<TestEvent1>({ i });
		}
		// sub destroyed immediately
	}

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);
	std::cout << "  Callbacks invoked: " << count.load() << "\n";
}

TEST(stress_subscription_ownership_transfer) {
	EventBusSync bus;
	int count = 0;

	std::vector<Subscription> subs;

	for (int i = 0; i < 100; ++i) {
		subs.push_back(bus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; }));
	}

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 100);

	std::vector<Subscription> subs2;
	for (auto& sub : subs) {
		subs2.push_back(std::move(sub));
	}

	bus.publish<TestEvent1>({ 1 });
	ASSERT_EQ(count, 100);

	subs2.clear();
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);

	bus.publish<TestEvent1>({ 2 });
	ASSERT_EQ(count, 100);
}

TEST(stress_callback_modifies_shared_state) {
	EventBusSync bus;
	std::vector<int> sharedVec;
	std::mutex mtx;

	constexpr int NUM_SUBSCRIBERS = 100;
	std::vector<Subscription> subs;

	for (int i = 0; i < NUM_SUBSCRIBERS; ++i) {
		subs.push_back(bus.subscribe<TestEvent1>([&, i/*by value*/](const TestEvent1& e) {
			std::lock_guard lock(mtx);
			sharedVec.push_back(i * 1000 + e.value);
		}));
	}

	bus.publish<TestEvent1>({ 42 });

	ASSERT_EQ(sharedVec.size(), NUM_SUBSCRIBERS);

	std::sort(sharedVec.begin(), sharedVec.end());
	for (int i = 0; i < NUM_SUBSCRIBERS; ++i) {
		ASSERT_EQ(sharedVec[i], i * 1000 + 42);
	}
}

TEST(break_multiple_unsubscribe_from_callback) {
	EventBusSync bus;
	int count1 = 0, count2 = 0, count3 = 0;

	Subscription sub1, sub2, sub3;

	sub1 = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		++count1;
		sub1.unsubscribe();
		sub2.unsubscribe();
		sub3.unsubscribe();
	});

	sub2 = bus.subscribe<TestEvent1>([&](const TestEvent1&) { count2++; });
	sub3 = bus.subscribe<TestEvent1>([&](const TestEvent1&) { count3++; });

	bus.publish<TestEvent1>({ 1 });

	ASSERT_EQ(count1, 1);
	ASSERT(count2 >= 1); // Depends on iteration order
	ASSERT(count3 >= 1);

	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 0);

	bus.publish<TestEvent1>({ 2 });
	ASSERT_EQ(count1, 1);
}

TEST(break_subscription_destroyed_during_callback) {
	EventBusSync bus;
	int count = 0;

	auto subPtr = std::make_unique<Subscription>(
		bus.subscribe<TestEvent1>([&](const TestEvent1&) {
			count++;
		})
	);

	auto sub_destroyer = bus.subscribe<TestEvent1>([&](const TestEvent1&) {
		// Destroy another subscription during callback
		subPtr.reset();
	});

	bus.publish<TestEvent1>({ 1 });

	ASSERT_EQ(count, 1);
	ASSERT_EQ(bus.subscriberCount<TestEvent1>(), 1); // Only destroyer remains
}

TEST(break_concurrent_publish_and_destroy_subscriptions) {
	EventBusSync bus;
	std::atomic<int> count{ 0 };
	std::atomic<bool> stop{ false };

	std::vector<std::unique_ptr<Subscription>> subs;
	std::mutex subsMtx;

	std::thread managerThread([&]() {
		for (int i = 0; i < 500; ++i) {
			auto sub = std::make_unique<Subscription>(
				bus.subscribe<TestEvent1>([&](const TestEvent1&) { count++; })
			);
			{
				std::lock_guard lock(subsMtx);
				subs.push_back(std::move(sub));
			}

			if (i % 10 == 0 && !subs.empty()) {
				std::lock_guard lock(subsMtx);
				subs.erase(subs.begin());
			}
		}
		stop.store(true);
	});

	std::thread publisherThread([&]() {
		int i = 0;
		while (!stop.load() || i < 100) {
			bus.publish<TestEvent1>({ i++ });
			std::this_thread::sleep_for(std::chrono::microseconds(100));
		}
	});

	managerThread.join();
	publisherThread.join();

	std::cout << "  Final subscriber count: " << bus.subscriberCount<TestEvent1>() << "\n";
	std::cout << "  Total callbacks: " << count.load() << "\n";
}

TEST(break_async_overflow_recovery) {
	EventBusSync syncBus;
	EventBusAsync asyncBus(syncBus);
	int count = 0;

	auto sub = syncBus.subscribe<TestEvent1>([&](const TestEvent1&) { ++count; });

	asyncBus.setMaxQueueSize<TestEvent1>(10);

	for (int i = 0; i < 10; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		ASSERT(ok);
	}

	for (int i = 10; i < 20; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		ASSERT(!ok); // Should fail
	}

	asyncBus.dispatch<TestEvent1>(5);
	ASSERT_EQ(count, 5);

	for (int i = 20; i < 25; ++i) {
		bool ok = asyncBus.publish<TestEvent1>({ i });
		ASSERT(ok);
	}

	size_t remaining = asyncBus.dispatch<TestEvent1>();
	ASSERT_EQ(remaining, 10); // 5 from initial + 5 new
	ASSERT_EQ(count, 15);
}

// ======================== MAIN ========================

int main() {
	std::cout << "============================================================\n";
	std::cout << "                       SUMMARY                              \n";
	std::cout << "============================================================\n";
	std::cout << "   Total tests:  " << g_stats.total.load() << "             \n";
	std::cout << "   Passed:       " << g_stats.passed.load() << "            \n";
	std::cout << "   Failed:       " << g_stats.failed.load() << "            \n";
	std::cout << "============================================================\n";

	if (g_stats.failed.load() == 0) {
		std::cout << "\nAll tests passed!\n";
		return 0;
	} else {
		std::cout << "\nSome tests failed!\n";
		return 1;
	}
}
