#ifndef SUBSCRIPTION_H
#define SUBSCRIPTION_H

#include <functional>

class Subscription
{
public:
    Subscription(std::function<void()> unsubscribe) : unsubscribe_(std::move(unsubscribe)) {}

    ~Subscription()
    {
        if (unsubscribe_)
            unsubscribe_();
    }

private:
    std::function<void()> unsubscribe_;
};

#endif /* SUBSCRIPTION_H */
