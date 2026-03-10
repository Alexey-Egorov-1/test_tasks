cmake_minimum_required(VERSION 3.14)
project(bybit_orderbook)

set(CMAKE_CXX_STANDARD 23)

find_package(Boost REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(OpenSSL REQUIRED) 


include_directories("src")
add_subdirectory(src)

