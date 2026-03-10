#pragma once

#include <functional>
#include <utility>
#include <cassert>


namespace event_bus {

/*
  RAII handle for managing event subscriptions. 
  Move-only, created only by EventBuses
 
  Example:
    {
        auto handle = pBus->subscribe<Event>([](const Event& e) { ... });
        // ...
    }  // handle destroyed -> automatic unsubscription
 */

class SubscriptionHandle {
public:
    ~SubscriptionHandle() {
        unsubscribe();
    }
    
    SubscriptionHandle() = delete;
    
    SubscriptionHandle(const SubscriptionHandle&)            = delete;
    SubscriptionHandle& operator=(const SubscriptionHandle&) = delete;

    SubscriptionHandle(SubscriptionHandle&& other) noexcept
    : unsubscribe_fn_(std::exchange(other.unsubscribe_fn_, nullptr)) {}
    

    SubscriptionHandle& operator=(SubscriptionHandle&& other) noexcept {
        if (this != &other) {
            unsubscribe();
            unsubscribe_fn_ = std::exchange(other.unsubscribe_fn_, nullptr);
        }
        return *this;
    }


    void unsubscribe() noexcept {
        if (unsubscribe_fn_) {
            // Defensive: std::function::operator() is not noexcept.
            // Also, mutex operations in removeCallback() can throw std::system_error.
            try {
                unsubscribe_fn_();
            } catch (const std::exception& e) {
                assert(false && "unsubscribe_fn_ threw!");
                // std::cerr << "Exception in unsubscribe: " << e.what() << '\n';
            } catch (...) {
                assert(false && "unsubscribe_fn_ threw unknown exception!");
            }
            unsubscribe_fn_ = nullptr;
        }
    }

    [[nodiscard]] bool isActive() const noexcept { return unsubscribe_fn_ != nullptr; }

private:

    // Only library components should be able to create SubscriptionHandle objects.
    // On one hand, developers will have to add new friends here (open/close principle).
    // On the other hand, the lib is tiny, and API-level open/close is not violated.
    // Inhereting every EventBus from abstract IEventBus would be an overkill.
    friend class SyncEventBus;
    friend class AsyncEventBus;
    
    // Could use std::move_only_function - it can be noexcept.
    // but as of end of 2025 it is not widely supported.
    // Using template with "requires" will allow any callable,
    // but it will make every subscription a unique type.
    
    // f is a lambda capturing [this, type, id] from EventBus.
    explicit SubscriptionHandle(std::function<void()> f) noexcept
        : unsubscribe_fn_(std::move(f)) {}
    std::function<void()> unsubscribe_fn_;
};

}  // namespace event_bus
