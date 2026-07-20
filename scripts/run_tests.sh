#!/usr/bin/env bash
# Build and run all automated tests (C++ ctest + Python pytest).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

BUILD_DIR="${BUILD_DIR:-$ROOT/build}"

echo "### Configure & build" >&2
cmake -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$BUILD_DIR" -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

echo "### C++ tests (ctest)" >&2
ctest --test-dir "$BUILD_DIR" --output-on-failure

echo "### Python tests (pytest)" >&2
python3 -m pip install -q -r requirements.txt
python3 -m pytest tests/ -v

echo "### All tests passed." >&2
