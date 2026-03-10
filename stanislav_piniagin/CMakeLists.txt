cmake_minimum_required(VERSION 3.20)
project(EventBusTask VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)


find_package(Threads REQUIRED)

# Add EventBusLib as subdirectory (library builds automatically if not built)
add_subdirectory(EventBusLib)

# EventBusTask - demo executable
add_executable(EventBusTask src/main.cpp)

# Link with library using alias (EventBus::EventBusLib)
target_link_libraries(EventBusTask PRIVATE EventBus::EventBusLib Threads::Threads)
