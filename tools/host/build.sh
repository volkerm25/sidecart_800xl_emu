#!/bin/sh
# Builds tools/host/a8test (800 with OS-B) and a8test-xl (800XL) on the
# Linux PC from the same core sources as the firmware, cpu.c and antic.c
# patched by rp/src/a8/patch_mcume.cmake as in the firmware build. For the
# test only, the OS ROMs are MCUME's arrays from the submodule; they never go
# into the firmware.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
CORE=$ROOT/third_party/MCUME/MCUME_pico/pico800
OUT=$ROOT/tools/host
mkdir -p "$OUT/build"
for f in cpu.c antic.c; do
  cmake -DMCUME_SOURCE="$CORE/$f" -DMCUME_PATCHED="$OUT/build/$f" \
        -P "$ROOT/rp/src/a8/patch_mcume.cmake"
done
SRC="$OUT/build/cpu.c $OUT/build/antic.c $CORE/gtia.c $CORE/pokey.c \
     $ROOT/rp/src/a8/a8machine.c $ROOT/rp/src/a8/a8sio.c \
     $ROOT/rp/src/a8/a8sound.c $ROOT/rp/src/a8/a8cart.c \
     $ROOT/rp/src/a8/a8state.c $OUT/a8test.c"
CFLAGS="-O2 -w -DA8_HOST_TEST -ffunction-sections -fdata-sections -Wl,--gc-sections -I$ROOT/rp/src/a8 -I$CORE -include $ROOT/rp/src/a8/a8core.h"
${CC:-gcc} $CFLAGS -o "$OUT/a8test" $SRC
${CC:-gcc} $CFLAGS -DA8TEST_OS_XL -o "$OUT/a8test-xl" $SRC
echo "Built $OUT/a8test and $OUT/a8test-xl"
