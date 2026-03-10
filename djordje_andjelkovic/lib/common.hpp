#pragma once

#include <functional>
#include <vector>
#include <mutex>
#include <thread>
#include <queue>
#include <condition_variable>
#include <type_traits>
#include <utility>
#include <concepts>
#include <iostream>


namespace eventbus {
    template <typename F, typename Event>
    concept EventCallback = std::invocable<F, const Event&>;

}
