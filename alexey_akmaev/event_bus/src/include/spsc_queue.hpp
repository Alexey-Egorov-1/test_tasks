#pragma once

#include <atomic>
#include <array>

namespace event_bus::detail {

template<typename T, std::size_t CapacityPow2>
class alignas(64) SPSCQueue {
    static_assert(std::has_single_bit(CapacityPow2), "Capacity must be power of two");
    static constexpr std::size_t mask = CapacityPow2 - 1;

public:
    SPSCQueue() noexcept = default;

    template<typename... Args>
    bool emplace(Args&&... args) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto next = (head + 1) & mask;

        if (next == tail_.load(std::memory_order_acquire))
            return false;

        std::construct_at(reinterpret_cast<T*>(&buffer_[head * sizeof(T)]), std::forward<Args>(args)...);

        head_.store(next, std::memory_order_release);
        return true;
    }

    template<typename Visitor>
    bool pop_and_visit(Visitor&& visitor) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);

        if (tail == head_.load(std::memory_order_acquire))
            return false;

        T* ptr = std::launder(reinterpret_cast<T*>(&buffer_[tail * sizeof(T)]));
        visitor(*ptr);
        std::destroy_at(ptr);

        tail_.store((tail + 1) & mask, std::memory_order_release);
        return true;
    }

private:
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
    alignas(T) std::array<std::byte, sizeof(T) * CapacityPow2> buffer_;
};

} // namespace event_bus::detail
