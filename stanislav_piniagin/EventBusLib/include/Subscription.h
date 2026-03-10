#ifndef SUBSCRIPTION_H
 #define SUBSCRIPTION_H

#include <functional>

// ------------------------ Subscription (RAII, move-only) ------------------------
class Subscription {
public:
    ~Subscription();
    Subscription();

	Subscription(const Subscription&) = delete;
	Subscription& operator=(const Subscription&) = delete;

    explicit Subscription(std::function<void()> unsubscribe_fn);
    // Move-only
    Subscription(Subscription&& o) noexcept;
    Subscription& operator=(Subscription&& o) noexcept;

    void unsubscribe();
    bool valid() const;
private:
	std::function<void()> unsubscribe_fn_;
	bool active_ = false;
};


#endif


