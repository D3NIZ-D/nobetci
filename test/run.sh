#!/bin/sh
# Tests the detection logic on a PC with memory checking.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Ilib/core/src test/test_core.cpp lib/core/src/*.cpp -o build/test_core
./build/test_core
