#pragma once

#include <array>
#include <memory>
#include <iostream>
#include <type_traits>

namespace event_bus::detail {

template<typename... Ts>
    struct are_unique : std::true_type {};

template<typename T, typename... Rest>
struct are_unique<T, Rest...> : std::bool_constant<
    (!std::is_same_v<T, Rest> && ...) && are_unique<Rest...>::value> {};

template<typename Event>
struct DefaultTraits {
    static constexpr std::size_t MaxSubs = 4;
    static constexpr std::size_t StorageSize = 64;
    static constexpr std::size_t MaxAlign = alignof(std::max_align_t);
};

template<typename Event, typename Traits = DefaultTraits<Event>>
class SubscriberStorage {
protected:
    static constexpr std::size_t StorageSize = Traits::StorageSize;
    static constexpr std::size_t MaxSubs = Traits::MaxSubs;

    struct Subscriber {
        void (*invoke)(void* s_ptr, std::size_t idx, const Event&) noexcept;
        void (*destroy)(void* s_ptr, std::size_t idx) noexcept;
    };

    alignas(Traits::MaxAlign) std::array<std::byte, StorageSize * MaxSubs> storage_;
    Subscriber subs_[MaxSubs];
    std::size_t subs_count_ = 0;

public:
    template<typename F>
    void subscribe(F&& f) noexcept {
        using Handler = std::decay_t<F>;
        static_assert(sizeof(Handler) <= StorageSize);

        if (subs_count_ >= MaxSubs) [[unlikely]] {
            std::cerr << "[FATAL] MaxSubs reached" << std::endl;
            std::terminate();
        }

        void* slot = storage_.data() + (subs_count_ * StorageSize);
        std::construct_at(static_cast<Handler*>(slot), std::forward<F>(f));

        subs_[subs_count_] = {
            [](void* s_ptr, std::size_t idx, const Event& ev) noexcept {
                auto* obj = std::launder(reinterpret_cast<Handler*>(
                    static_cast<std::byte*>(s_ptr) + (idx * StorageSize)));
                (*obj)(ev);
            },
            [](void* s_ptr, std::size_t idx) noexcept {
                auto* obj = std::launder(reinterpret_cast<Handler*>(
                    static_cast<std::byte*>(s_ptr) + (idx * StorageSize)));
                std::destroy_at(obj);
            }
        };
        ++subs_count_;
    }

    ~SubscriberStorage() {
        for (std::size_t i = 0; i < subs_count_; ++i) {
            subs_[i].destroy(storage_.data(), i);
        }
    }
};
} // namespace event_bus::detail
