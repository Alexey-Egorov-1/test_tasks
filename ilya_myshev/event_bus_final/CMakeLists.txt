cmake_minimum_required(VERSION 3.15)
project(EventBus LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)

add_library(eventbus INTERFACE)

add_executable(eventbus_demo src/main.cpp)
target_link_libraries(eventbus_demo PRIVATE eventbus)

if (UNIX)
    target_link_libraries(eventbus_demo PRIVATE pthread)
endif()