#!/usr/bin/env sh
# Usage: scripts/build.sh [extra cmake options]
set -eu
cd "$(dirname "$0")/.."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build -j
