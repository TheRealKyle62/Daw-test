#!/bin/sh
# Builds src/wasm/offline.wasm, the whole-buffer processing module.
set -e
cd "$(dirname "$0")/.."
clang++ --target=wasm32 -std=c++20 -nostdlib -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -O3 -ffp-contract=off \
  -msimd128 -mbulk-memory -mnontrapping-fptoint -mmultivalue -Wall -Wno-unused-function -Wno-overloaded-virtual \
  -Wl,--no-entry -Wl,--export=__heap_base -Wl,-z,stack-size=262144 -Wl,--initial-memory=16777216 -Wl,--max-memory=2147483648 \
  -o "${1:-src/wasm/offline.wasm}" engine/offline/offline.cpp
ls -l "${1:-src/wasm/offline.wasm}"
