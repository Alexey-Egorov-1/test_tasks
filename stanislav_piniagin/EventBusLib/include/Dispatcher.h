#ifndef DISPATCHER_H
 #define DISPATCHER_H

#include <functional>
#include <iostream>
#include <mutex>
#include <memory>
#include <atomic>
#include <vector>

// ------------------------ Dispatcher per event type ------------------------
// Copy-on-Write: Lock-free publish() with atomic shared_ptr snapshot.
// Subscribe/unsubscribe copy entire vector under mutex (O(n)).
// See README.md for design rationale and trade-offs.
template <typename EventT>
class Dispatcher {
public:
	using Callback = std::function<void(const EventT&)>;

private:
	struct SubEntry
	{ 
		uint64_t id;
		Callback callback;
	};

	// Atmoic is used to be able to call callbacks and change the vector concurrently.
	// Here, both std::shared_ptr and std:;atomic is necessary because we want publisher
	// to always work with the old copy of data even if someone makes subscribe/unsubscribe.
	// and already modifies the vector


	// Vector here is optimal because we assume that subscribe()/unsubscribe() are rare compared to publish().
	// In publish we iterate over all the events, so don't need fast access to one particular event
	std::atomic<std::shared_ptr<std::vector<SubEntry>>> subscribers_;
	std::mutex modifyMtx_; // mutex to avoid two modifications at the same time
	std::atomic<uint64_t> nextId_{ 1 };

public:
	Dispatcher() {
		subscribers_.store(std::make_shared<std::vector<SubEntry>>());
	}

	// Subscribe: returns id
	uint64_t subscribe(Callback cb) {
		std::lock_guard guard(modifyMtx_);
		auto old = subscribers_.load();
		auto copy = std::make_shared<std::vector<SubEntry>>(*old);
		uint64_t id = nextId_.fetch_add(1, std::memory_order_relaxed);
		copy->push_back(SubEntry{ id, std::move(cb) });
		subscribers_.store(copy, std::memory_order_release); // excessive here, we can do just relaxed here
		return id;
	}

	// Unsubscribe by id
	void unsubscribe(uint64_t id) {
		std::lock_guard guard(modifyMtx_);
		auto old = subscribers_.load();
		auto copy = std::make_shared<std::vector<SubEntry>>();
		copy->reserve(old->size());
		for (auto& sub : *old) {
			if (sub.id != id)
				copy->push_back(sub);
		}
		subscribers_.store(copy, std::memory_order_release);
	}

	// Publish: iterate over current snapshot (no locks).
	void publish(const EventT& event) const noexcept {
		auto snap = subscribers_.load(std::memory_order_acquire);
		for (const auto& sub : *snap) {
			// We catch exceptions from user callbacks to avoid letting a single subscriber crash bus.
			try {
				sub.callback(event);
			}
			catch (const std::exception& ex) {
				std::cerr << "[Dispatcher] callback threw: " << ex.what() << "\n";
			}
			catch (...) {
				std::cerr << "[Dispatcher] callback threw unknown exception\n";
			}
		}
	}

	// Number of subscribers (snapshot)
	size_t subscriber_count() const {
		auto snap = subscribers_.load(std::memory_order_acquire);
		return snap->size();
	}
};

#endif
