cmake_minimum_required(VERSION 3.14)
project(EventBus LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(event_bus INTERFACE)
target_include_directories(event_bus INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(bus_test src/main.cpp)
target_link_libraries(bus_test PRIVATE event_bus)
