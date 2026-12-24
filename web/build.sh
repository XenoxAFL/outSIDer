#!/bin/bash
# Builds web/site/outsider.wasm with the Zig toolchain (pip install ziglang).
set -e
cd "$(dirname "$0")"
ROOT=..
ZIG="python3 -m ziglang"
mkdir -p obj
FLAGS="-target wasm32-wasi -O3 -fno-exceptions -include src/wasm_compat.h -I$ROOT/source/engine -I$ROOT/external/residfp -I$ROOT/external/residfp/residfp -I$ROOT/external/residfp/resample -DNDEBUG -w"
SRC="src/outsider_wasm.cpp $ROOT/source/engine/SidEngine.cpp"
for f in Dac EnvelopeGenerator ExternalFilter Filter Filter6581 Filter8580 FilterModelConfig FilterModelConfig6581 FilterModelConfig8580 Integrator6581 Integrator8580 OpAmp SID Spline State WaveformCalculator WaveformGenerator; do
    SRC="$SRC $ROOT/external/residfp/$f.cpp"
done
SRC="$SRC $ROOT/external/residfp/version.cc $ROOT/external/residfp/resample/SincResampler.cpp $ROOT/external/residfp/residfp/residfp.cpp"
OBJS=""
for s in $SRC; do
    o="obj/$(basename ${s%.*}).o"
    $ZIG c++ $FLAGS -std=c++17 -c "$s" -o "$o"
    OBJS="$OBJS $o"
done
$ZIG c++ -target wasm32-wasi -O3 -mexec-model=reactor -Wl,--export-dynamic -Wl,--strip-all $OBJS -o site/outsider.wasm
ls -la site/outsider.wasm
