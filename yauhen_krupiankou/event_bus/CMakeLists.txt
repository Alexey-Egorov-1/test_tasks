cmake_minimum_required(VERSION 3.23)
project(event_bus_project)

set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libstdc++")

message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

add_executable(
    event_bus
    src/main.cpp
    src/EventBus.cpp
    src/EventBusAsync.cpp
)

target_sources(
    event_bus
    PRIVATE
    FILE_SET HEADERS
    FILES
    src/EventBus.h
    src/EventBusAsync.h
)

if(MSVC)
    target_compile_options(event_bus PRIVATE /W4)
else()
    target_compile_options(event_bus PRIVATE -Wall -Wextra -Wpedantic)
endif()
