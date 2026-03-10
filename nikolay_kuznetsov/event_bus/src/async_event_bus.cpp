
#include "event_bus/async_event_bus.hpp"

std::size_t event_bus::AsyncEventBus::dispatch(std::size_t max_events) {
  std::size_t processed = 0;
  std::exception_ptr first_ep;

  while (processed < max_events) {
    std::function<void()> work_func;
    {
      std::lock_guard<std::mutex> lk(work_queue_mtx_);
      if (work_queue_.empty())
        break;
      work_func = std::move(work_queue_.front());
      work_queue_.pop();
    }

    work_func();

    ++processed;
  }

  return processed;
}
