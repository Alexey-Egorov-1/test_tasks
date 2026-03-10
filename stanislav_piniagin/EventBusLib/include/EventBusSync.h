#ifndef EVENTBUSSYNC_H
#define EVENTBUSSYNC_H

#include <unordered_map>
#include <memory>
#include <typeindex>
#include <shared_mutex>

#include "Dispatcher.h"
#include "Subscription.h"

// ------------------------ EventBusSync ------------------------
// Provides typed subscribe<EventT>(cb) -> Subscription
// and publish<EventT>(event) which calls callbacks synchronously.
class EventBusSync {
public:
	EventBusSync() = default;

	template<typename EventT, typename F>
	Subscription subscribe(F&& func) {
		static_assert(std::is_invocable_v<F, const EventT&>, "Callback must be invocable with (const EventT&)");

		auto& dispatcher = getOrCreateDispatcher<EventT>();
		auto id = dispatcher.subscribe(typename Dispatcher<EventT>::Callback(std::forward<F>(func)));

		std::weak_ptr<void> weak_disp;
		{
			std::shared_lock s(mapMtx_);
			auto it = dispatchers_.find(typeid(EventT));
			if (it != dispatchers_.end())
				weak_disp = it->second;
		}
		auto unsubscribe = [weak_disp, id]() {
			if (auto shared = weak_disp.lock()) {
				auto dispatcher = std::static_pointer_cast<Dispatcher<EventT>>(shared);
				dispatcher->unsubscribe(id);
			}
		};
		return Subscription(std::move(unsubscribe));
	}

	template<typename EventT>
	void publish(const EventT& event) const noexcept {
		std::shared_lock s(mapMtx_);
		auto it = dispatchers_.find(typeid(EventT));
		if (it == dispatchers_.end())
			return;
		auto dispatcher = std::static_pointer_cast<Dispatcher<EventT>>(it->second);
		dispatcher->publish(event);
	}

	// Debug helper
	template<typename EventT>
	size_t subscriberCount() const {
		std::shared_lock s(mapMtx_);
		auto it = dispatchers_.find(typeid(EventT));
		if (it == dispatchers_.end())
			return 0;
		auto dispatcher = std::static_pointer_cast<Dispatcher<EventT>>(it->second);
		return dispatcher->subscriber_count();
	}

private:
	template<typename EventT>
	Dispatcher<EventT>& getOrCreateDispatcher() {
		std::type_index typeIndex = typeid(EventT);
		{
			std::shared_lock s(mapMtx_);
			auto it = dispatchers_.find(typeIndex);
			if (it != dispatchers_.end()) {
				return *std::static_pointer_cast<Dispatcher<EventT>>(it->second);
			}
		}

		std::unique_lock lock(mapMtx_);

		// Double-check after acquiring write lock
		// Between releasing read lock and acquiring write lock, another thread
		// may have created the dispatcher. Without this check, we would create
		// a duplicate dispatcher -> different subscribers would receive different events.
		auto it = dispatchers_.find(typeIndex);
		if (it != dispatchers_.end()) {
			return *std::static_pointer_cast<Dispatcher<EventT>>(it->second);
		}

		auto dispatcher = std::make_shared<Dispatcher<EventT>>();
		dispatchers_.emplace(typeIndex, dispatcher);
		return *dispatcher;
	}

	/// @brief without std:shared_ptr it's unclear how to implement unsubscribe function.
	/// In general, the pointer is necessary to don't expose the type and use void
	std::unordered_map<std::type_index, std::shared_ptr<void>> dispatchers_;
	mutable std::shared_mutex mapMtx_;
};

#endif
