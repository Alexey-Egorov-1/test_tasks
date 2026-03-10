#ifndef EVENTBUSASYNC_H
#define EVENTBUSASYNC_H

#include <memory>
#include <deque>
#include <any>

#include "EventBusSync.h"

static constexpr size_t MAX_QUEUE_LENGTH = 1024;  // default max queue length per event type

// ------------------------ EventBusAsync (enqueue + dispatch) ------------------------
// Per-event-type queue: publish(event) enqueues, dispatch<EventT>() processes in calling thread.
// Thread-safety: publish() fully thread-safe. dispatch() thread-safe but concurrent calls on
// same EventT cause non-deterministic order. See README.md for details.
class EventBusAsync {
	struct QueueData {
		std::mutex mtx;
		std::deque<std::any> queue;  // Type erasure, ~5-10ns overhead. See README.md for alternatives.
		size_t maxSize = MAX_QUEUE_LENGTH;
	};

	std::unordered_map<std::type_index, std::shared_ptr<QueueData>> queues_;
	mutable std::shared_mutex queuesMtx_;
	EventBusSync& syncBus_; // underlying dispatching logic reuses sync bus to call callbacks

	std::shared_ptr<QueueData> getOrCreateQueue(const std::type_index& typeIndex) {
		{
			std::shared_lock s(queuesMtx_);
			auto it = queues_.find(typeIndex);
			if (it != queues_.end()) return it->second;
		}
		std::unique_lock u(queuesMtx_);
		auto it = queues_.find(typeIndex);
		if (it == queues_.end()) {
			auto data = std::make_shared<QueueData>();
			queues_.emplace(typeIndex, data);
			return data;
		}
		else {
			return it->second;
		}
	}

public:
	explicit EventBusAsync(EventBusSync& syncBus);

	template<typename EventT>
	void setMaxQueueSize(size_t maxSize) {
		auto data = getOrCreateQueue(typeid(EventT));
		std::lock_guard lockGuard(data->mtx);
		data->maxSize = maxSize;
	}

	template<typename EventT>
	bool publish(const EventT& event) {
		auto& typeId = typeid(EventT);
		auto data = getOrCreateQueue(typeId);
		std::lock_guard lk(data->mtx);
		if (data->queue.size() >= data->maxSize) {
			// drop
			return false;
		}
		data->queue.emplace_back(event);
		return true;
	}

	template<typename EventT>
	size_t dispatch(size_t maxToProcess = MAX_QUEUE_LENGTH) {
		auto& typeId = typeid(EventT);
		std::shared_ptr<QueueData> data;
		{
			std::shared_lock lock(queuesMtx_);
			auto it = queues_.find(typeId);
			if (it == queues_.end())
				return 0;
			data = it->second;
		}
		size_t processed = 0;
		// move out queued events to local buffer to minimize lock hold
		std::deque<std::any> local;
		{
			std::lock_guard lk(data->mtx);
			while (!data->queue.empty() && processed < maxToProcess) {
				local.push_back(std::move(data->queue.front()));
				data->queue.pop_front();
				++processed;
			}
		}

		for (auto& elem : local) {
			try {
				// unsafe_any_cast will throw if wrong type but we ensure it's correct at publish time
				const EventT& event = std::any_cast<const EventT&>(elem);
				// delegate to sync bus's publish (fast path)
				syncBus_.publish<EventT>(event);
			}
			catch (const std::bad_any_cast&) {
				std::cerr << "[EventBusAsync] bad_any_cast during dispatch\n";
			}
		}
		return processed;
	}
};

#endif
