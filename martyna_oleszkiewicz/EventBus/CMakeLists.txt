cmake_minimum_required(VERSION 3.15)
project(EventBus LANGUAGES CXX VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(EventBus STATIC src/EventBusAsync.cpp)
target_include_directories(EventBus PUBLIC include)

add_executable(demo examples/main.cpp)
target_link_libraries(demo PRIVATE EventBus)
