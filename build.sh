#!/bin/sh
# Public macOS build for the frozen PS5 Center 1.0.0 sources. See BUILDING.md.
set -eu
cd "$(dirname "$0")"
: "${SDK:?set SDK}" "${LLVM:?set LLVM}" "${PS5_NATIVE_TOOL:?set PS5_NATIVE_TOOL}"
export SDK LLVM PS5_NATIVE_TOOL
python3 build-system/build.py engine "$@"
python3 build-system/build.py center "$@"
echo "out/center/PPSA99951.zip"
