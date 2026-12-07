#!/usr/bin/env bash
# Build AVM on Linux (Ninja, RelWithDebInfo)
set -euo pipefail

cd "$(dirname "$0")/.."

command -v cmake >/dev/null 2>&1 || { echo "error: cmake not found in PATH" >&2; exit 1; }
command -v ninja >/dev/null 2>&1 || { echo "error: ninja not found in PATH" >&2; exit 1; }

cmake --preset linux-ninja
cmake --build --preset linux-ninja

echo "Build succeeded: build/linux/avm"
echo "Run: ./build/linux/avm --config configs/static_demo.yaml"
