#!/usr/bin/env bash
# Build and run the hardware-free tests under AddressSanitizer + UndefinedBehaviorSanitizer.
# Satisfies task 10 ("GCC + Clang + sanitizer builds"). Pure unit tests need no hardware.
#
# Usage: ./test/run_sanitizer.sh [gcc|clang]
set -euo pipefail

SRC="$(cd "$(dirname "$0")/.." && pwd)"
CC="${1:-cc}"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer -g"

BUILD="${BUILD_DIR:-$SRC/build-tests-san/$CC}"
mkdir -p "$BUILD"

echo "==> Building tests under sanitizers ($CC)"
cmake -S "$SRC" -B "$BUILD" -DBUILD_TESTS=ON -DCMAKE_C_COMPILER="$CC" \
     -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="$SAN" -DCMAKE_EXE_LINKER_FLAGS="-no-pie" \
     "${@:2}" >"$BUILD/san_build.log" 2>&1 || { cat "$BUILD/san_build.log"; exit 1; }
cmake --build "$BUILD" -j"$(nproc)" >>"$BUILD/san_build.log" 2>&1 || { cat "$BUILD/san_build.log"; exit 1; }

echo "==> Running under ASan+UBSan"
export ASAN_OPTIONS=detect_leaks=1:abort_on_error=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
ctest --test-dir "$BUILD" --output-on-failure

echo "==> All sanitizer tests passed"
