#!/bin/sh
# Builds the port on Linux: SpyHunter2 with libdxcompiler.so and the compiler folder in out/build/linux-release (or in
# $SPY_BUILD_DIR). Needs clang, lld, cmake, ninja, git and the development packages SDL builds against (README.md).
# The first start of the program then builds the game's code, SpyHunter2.so.
set -e
cd "$(dirname "$0")/.."
if [ ! -f assets/default.xbe ]; then
    echo "assets/default.xbe is missing: extract it from your disc image first:"
    echo "  python3 tools/xiso.py extract <your disc image.iso> assets"
    exit 1
fi
build="${SPY_BUILD_DIR:-out/build/linux-release}"
[ -f "$build/build.ninja" ] || cmake --preset linux-release -B "$build"
cmake --build "$build" "$@"
echo BUILD OK
