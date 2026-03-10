cmake_minimum_required(VERSION 3.20)
project(EventBusLib VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler version requirements for C++20 features (std::atomic<shared_ptr>)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS "12.0")
        message(FATAL_ERROR "GCC version must be at least 12.0 for full C++20 support (found ${CMAKE_CXX_COMPILER_VERSION})")
    endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS "14.0")
        message(FATAL_ERROR "Clang version must be at least 14.0 for full C++20 support (found ${CMAKE_CXX_COMPILER_VERSION})")
    endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS "19.30")
        message(FATAL_ERROR "MSVC version must be at least 19.30 (VS 2022) for full C++20 support (found ${CMAKE_CXX_COMPILER_VERSION})")
    endif()
endif()

# EventBusLib - static library
add_library(EventBusLib STATIC
    src/EventBusAsync.cpp
    src/EventBusLib.cpp
    src/Subscription.cpp
    include/Dispatcher.h
    include/EventBusAsync.h
    include/EventBusSync.h
    include/Subscription.h
)

# Public headers are in include/ directory
target_include_directories(EventBusLib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Alias for consistency when used via add_subdirectory
add_library(EventBus::EventBusLib ALIAS EventBusLib)
