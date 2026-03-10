#include "EventBus.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <shared_mutex>
#include <typeindex>
#include <utility>

EventBusDetails::CallbackToken::CallbackToken(
    EventBus& owner, std::weak_ptr<ICallbackStorage> storage)
    : _owner(&owner)
    , _callbackStorage(std::move(storage))
{
}

EventBusDetails::CallbackToken::CallbackToken(CallbackToken&& other) noexcept
    : _owner(other._owner)
    , _callbackStorage(std::move(other._callbackStorage))
{
    other.detach();
}

EventBusDetails::CallbackToken& EventBusDetails::CallbackToken::operator=(CallbackToken&& other) noexcept
{
    if (this == &other) {
        return *this;
    }

    reset();

    _owner = other._owner;
    _callbackStorage = std::move(other._callbackStorage);

    other.detach();

    return *this;
}

bool EventBusDetails::CallbackToken::isValid() const
{
    return !_callbackStorage.expired();
}

void EventBusDetails::CallbackToken::detach()
{
    _callbackStorage.reset();
    _owner = nullptr;
}

void EventBusDetails::CallbackToken::reset()
{
    if (const std::shared_ptr<ICallbackStorage> callbackStorage = _callbackStorage.lock()) {
        // INVARIANT: _owner owns _storage, therefore valid _storage implies valid _owner
        assert(_owner);

        _owner->_unsubscribe(*this);
        _callbackStorage.reset();
    }
}

EventBusDetails::CallbackToken::~CallbackToken() noexcept
{
    reset();
}

void EventBus::_unsubscribe(const CallbackToken& token)
{
    const std::unique_lock<std::shared_mutex> lock { _callbacksMutex };

    // INVARIANT: token is valid
    assert(token.isValid());

    // INVARIANT: token belongs to this EventBus
    assert(token._owner == this);

    const std::shared_ptr<ICallbackStorage> callbackStorage = token._callbackStorage.lock();

    // INVARIANT: token refers to existing storage
    assert(callbackStorage);

    const auto eventCallbacksIt = _callbacks.find(callbackStorage->eventType());

    // INVARIANT: storage is registered under its event type
    assert(eventCallbacksIt != _callbacks.end());

    Callbacks& eventCallbacks = eventCallbacksIt->second;

    const auto storageIt = std::ranges::find(eventCallbacks, callbackStorage);

    // INVARIANT: token refers to registered storage
    assert(storageIt != eventCallbacks.end());

    eventCallbacks.erase(storageIt);

    if (eventCallbacks.empty()) {
        _callbacks.erase(eventCallbacksIt);
    }
}

EventBus::Callbacks EventBus::_copyCallbacks(std::type_index eventType) const
{
    const std::shared_lock<std::shared_mutex> lock { _callbacksMutex };

    const auto eventCallbacksIt = _callbacks.find(eventType);
    if (eventCallbacksIt == _callbacks.end()) {
        return {};
    }

    return eventCallbacksIt->second;
}
