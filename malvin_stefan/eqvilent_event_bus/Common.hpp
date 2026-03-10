#pragma once
#include <functional>

template<typename EventType>
using Callback = std::function<void(const EventType&)>;

