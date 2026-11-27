#!/bin/sh
# Builds tools/host/a8test (800 with OS-B) and a8test-xl (800XL) on the
# Linux PC from the same core sources as the firmware. For the test only,
# the OS ROMs are MCUME's arrays from the submodule; they never go into the
# firmware.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
CORE=$ROOT/third_party/MCUME/MCUME_pico/pico800
OUT=$ROOT/tools/host
SRC="$CORE/cpu.c $CORE/antic.c $CORE/gtia.c $CORE/pokey.c \
     $ROOT/rp/src/a8/a8machine.c $OUT/a8test.c"
CFLAGS="-O2 -w -DA8_HOST_TEST -ffunction-sections -fdata-sections -Wl,--gc-sections -I$ROOT/rp/src/a8 -I$CORE -include $ROOT/rp/src/a8/a8core.h"
${CC:-gcc} $CFLAGS -o "$OUT/a8test" $SRC
${CC:-gcc} $CFLAGS -DA8TEST_OS_XL -o "$OUT/a8test-xl" $SRC
echo "Built $OUT/a8test and $OUT/a8test-xl"
