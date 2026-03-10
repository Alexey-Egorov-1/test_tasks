#!/usr/bin/env bash
set -e  # stop if any command fails

# Configuration
BUILD_DIR="build"
CXX_COMPILER="/usr/bin/clang++-18"

echo "==> Configuring with CMake"
cmake -S . -B "$BUILD_DIR" -DCMAKE_CXX_COMPILER="$CXX_COMPILER"

echo "==> Building"
cmake --build "$BUILD_DIR" -j"$(nproc)"

echo "==> Running"
"./$BUILD_DIR/eventbus_demo"
