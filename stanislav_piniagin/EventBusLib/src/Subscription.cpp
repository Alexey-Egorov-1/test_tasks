#include "Subscription.h"

Subscription::~Subscription()
{
	unsubscribe();
}

Subscription::Subscription(std::function<void()> unsubscribe_fn) : unsubscribe_fn_(std::move(unsubscribe_fn)), active_(true)
{

}

Subscription::Subscription(Subscription&& o) noexcept : unsubscribe_fn_(std::move(o.unsubscribe_fn_)), active_(o.active_)
{
	o.active_ = false;
}

Subscription::Subscription() = default;

Subscription& Subscription::operator=(Subscription&& o) noexcept
{
	if (this != &o) {
		unsubscribe();
		unsubscribe_fn_ = std::move(o.unsubscribe_fn_);
		active_ = o.active_;
		o.active_ = false;
	}
	return *this;
}

void Subscription::unsubscribe()
{
	if (active_ && unsubscribe_fn_) {
		try {
			unsubscribe_fn_();
		}
		catch (...) {
			/* never let unsubscribe throw */
		}
		active_ = false;
	}
}

bool Subscription::valid() const
{
	return active_;
}

