cmake_minimum_required(VERSION 3.15)
project(EqvilentEventBus VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Define the executable
add_executable(EqvilentEventBus
    main.cpp
)

# Header files (for IDE integration)
set(HEADER_FILES
    AsyncEventBus.hpp
    CallbackStorage.hpp
    Common.hpp
    Events.hpp
    SyncEventBus.hpp
)

# Add headers to target for better IDE support
target_sources(EqvilentEventBus PRIVATE ${HEADER_FILES})

# Include directories (current directory for headers)
target_include_directories(EqvilentEventBus PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Compiler-specific options
if(MSVC)
    # MSVC-specific flags
    target_compile_options(EqvilentEventBus PRIVATE
        /W4          # Warning level 4
        /WX-         # Don't treat warnings as errors (remove - to enable)
        /permissive- # Standards conformance mode
        /Zc:__cplusplus # Enable updated __cplusplus macro
    )
    
    # Set runtime library
    set_property(TARGET EqvilentEventBus PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # GCC/Clang-specific flags
    target_compile_options(EqvilentEventBus PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

find_package(Threads REQUIRED)
target_link_libraries(EqvilentEventBus PRIVATE Threads::Threads)

# Platform-specific settings
if(WIN32)
    # Windows-specific settings if needed
    target_compile_definitions(EqvilentEventBus PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX # Prevent Windows.h from defining min/max macros
    )
endif()

# Set output directories
set_target_properties(EqvilentEventBus PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
)

install(FILES ${HEADER_FILES}
    DESTINATION include/EqvilentEventBus
)

# Print build configuration
message(STATUS "")
message(STATUS "========== Build Configuration ==========")
message(STATUS "Project: ${PROJECT_NAME} ${PROJECT_VERSION}")
message(STATUS "C++ Standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "=========================================")
message(STATUS "")
