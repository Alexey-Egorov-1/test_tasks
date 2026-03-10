cmake_minimum_required(VERSION 3.23)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
 
message(STATUS "C++ compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ compiler ID: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "C++ compiler version: ${CMAKE_CXX_COMPILER_VERSION}")

# Header-only library (INTERFACE)
add_library(event_bus INTERFACE)
target_include_directories(event_bus INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
 
# Enforce [[nodiscard]] checking for library consumers
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(event_bus INTERFACE -Werror=unused-result)
elseif(MSVC)
    target_compile_options(event_bus INTERFACE /we4834)
endif()
 
# Tests
add_executable(test_event_bus
    tests/test_main.cpp
)
target_include_directories(test_event_bus PRIVATE tests)
target_link_libraries(test_event_bus PRIVATE event_bus)
 
# Compiler warnings (platform-specific)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_event_bus PRIVATE -Wall -Wextra)
elseif(MSVC)
    target_compile_options(test_event_bus PRIVATE /W4)
endif()
 
# Threading support
find_package(Threads REQUIRED)
target_link_libraries(test_event_bus PRIVATE Threads::Threads)