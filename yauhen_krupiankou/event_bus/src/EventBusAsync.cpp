#include "EventBusAsync.h"

#include <cassert>
#include <iterator>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stop_token>
#include <typeindex>
#include <utility>

EventBusAsyncDetails::CallbackToken::CallbackToken(
    EventBusAsync& owner, std::weak_ptr<ICallbackStorage> storage)
    : _owner(&owner)
    , _callbackStorage(std::move(storage))
{
}

EventBusAsyncDetails::CallbackToken::CallbackToken(CallbackToken&& other) noexcept
    : _owner(other._owner)
    , _callbackStorage(std::move(other._callbackStorage))
{
    other.detach();
}

EventBusAsyncDetails::CallbackToken& EventBusAsyncDetails::CallbackToken::operator=(CallbackToken&& other) noexcept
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

bool EventBusAsyncDetails::CallbackToken::isValid() const
{
    return !_callbackStorage.expired();
}

void EventBusAsyncDetails::CallbackToken::detach()
{
    _callbackStorage.reset();
    _owner = nullptr;
}

void EventBusAsyncDetails::CallbackToken::reset()
{
    if (const std::shared_ptr<ICallbackStorage> storage = _callbackStorage.lock()) {
        // INVARIANT: _owner owns _storage, therefore valid _storage implies valid _owner
        assert(_owner);
        _owner->_unsubscribe(*this);
        _callbackStorage.reset();
    }
}

EventBusAsyncDetails::CallbackToken::~CallbackToken() noexcept
{
    reset();
}

void EventBusAsync::dispatch(std::stop_token stopToken)
{
    _removeStaleCallbacks();

    Events events = _takeEvents();
    if (events.empty()) {
        return;
    }

    const CallbackMap callbacks = _findCallbacks(events);
    if (callbacks.empty()) {
        return;
    }

    for (auto eventStorageIt = events.begin(); eventStorageIt != events.end(); ++eventStorageIt) {
        const std::unique_ptr<IEventStorage>& eventStorage = *eventStorageIt;

        // INVARIANT: eventStorage is valid
        assert(eventStorage);

        const auto eventCallbacksIt = callbacks.find(eventStorage->eventType());
        if (eventCallbacksIt == callbacks.end()) {
            continue;
        }

        const Callbacks& eventCallbacks = eventCallbacksIt->second;
        for (const std::shared_ptr<ICallbackStorage>& callbackStorage : eventCallbacks) {
            // INVARIANT: callbackStorage is valid
            assert(callbackStorage);

            if (stopToken.stop_requested()) {
                _restoreTakenEvents(eventStorageIt, events.end());
                return;
            }

            callbackStorage->call(*eventStorage);
        }
    }
}

void EventBusAsync::_unsubscribe(const CallbackToken& token)
{
    // INVARIANT: token is valid
    assert(token.isValid());

    // INVARIANT: token belongs to this EventBus
    assert(token._owner == this);

    const std::shared_ptr<ICallbackStorage> storage = token._callbackStorage.lock();

    // INVARIANT: token refers to existing storage
    assert(storage);

    _hasStaleCallbacks.store(true);
    storage->deleteLater();
}

void EventBusAsync::_removeStaleCallbacks()
{
    if (!_hasStaleCallbacks.exchange(false)) {
        return;
    }

    {
        const std::unique_lock<std::shared_mutex> lock { _callbacksMutex };

        for (auto& [eventType, callbacks] : _callbacks) {
            std::erase_if(callbacks, [](const std::shared_ptr<ICallbackStorage>& storage) {
                // INVARIANT: storage is valid
                assert(storage);

                return storage->isMarkedForDeletion();
            });
        }

        std::erase_if(_callbacks, [](const std::pair<const std::type_index, Callbacks>& pair) {
            return pair.second.empty();
        });
    }
}

EventBusAsync::Events EventBusAsync::_takeEvents()
{
    const std::scoped_lock<std::mutex> lock { _eventsMutex };

    return std::exchange(_events, {});
}

void EventBusAsync::_restoreTakenEvents(Events::iterator begin, Events::iterator end)
{
    const std::scoped_lock<std::mutex> lock { _eventsMutex };

    _events.insert(_events.begin(), std::make_move_iterator(begin), std::make_move_iterator(end));
}

EventBusAsync::CallbackMap EventBusAsync::_findCallbacks(const Events& events) const
{
    CallbackMap result;

    for (const std::unique_ptr<IEventStorage>& eventStorage : events) {
        // INVARIANT: eventStorage is valid
        assert(eventStorage);

        result.try_emplace(eventStorage->eventType());
    }

    {
        const std::shared_lock<std::shared_mutex> lock { _callbacksMutex };

        for (auto& [eventType, callbacks] : result) {
            const auto eventCallbacksIt = _callbacks.find(eventType);
            if (eventCallbacksIt != _callbacks.end()) {
                callbacks = eventCallbacksIt->second;
            }
        }
    }

    return result;
}
