cmake_minimum_required(VERSION 3.16)

project(event_bus
  VERSION 0.1.0
  LANGUAGES CXX
)

add_library(${PROJECT_NAME}
  ${CMAKE_CURRENT_SOURCE_DIR}/src/async_event_bus.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/subscription.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/subscriber_storage.cpp
  )

target_include_directories(${PROJECT_NAME}
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)

target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)

add_executable(${PROJECT_NAME}_example
  ${CMAKE_CURRENT_SOURCE_DIR}/example/demo_event_bus.cpp
)

target_link_libraries(${PROJECT_NAME}_example ${PROJECT_NAME})

target_include_directories(${PROJECT_NAME}_example
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_features(${PROJECT_NAME}_example PUBLIC cxx_std_23)

target_compile_options(${PROJECT_NAME}_example PRIVATE -Wall -Wextra -Wpedantic)
