#!/bin/bash
# 在 Mac 或 Linux 上交叉編譯 Windows x64 版並打包成免安裝 zip。
# 需要：cmake、mingw-w64（macOS 可用 brew install mingw-w64）、python3。
set -euo pipefail
cd "$(dirname "$0")/.."

# 與平台無關的測試先在本機跑一次
mkdir -p build/host
${CXX:-c++} -std=c++20 -O1 tests/core_tests.cpp src/core/*.cpp -o build/host/core_tests
build/host/core_tests | tail -1

cmake -S . -B build/win -DCMAKE_TOOLCHAIN_FILE="$PWD/scripts/mingw-toolchain.cmake" >/dev/null
cmake --build build/win -j4 | grep -E "warning|error" || true
python3 -I scripts/package.py build/win/LivePen.exe
