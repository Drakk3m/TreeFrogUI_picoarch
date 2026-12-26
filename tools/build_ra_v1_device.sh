#!/usr/bin/env bash
set -euo pipefail
sdk=$(realpath "$1")
rc=$(realpath "$2")
work=$3
mkdir -p "$work"
work=$(realpath "$work")
cd "$(dirname "$0")/.."
common="${RA_V1_ENHANCED_COMMON:-../FrogUI/common}"
test -f "$common/ra_platform_v1.h"
bin="${RA_V1_BIN:-$work/picoarch-milestone-b}"
link_address=
if [ "${RA_V1_HIGH:-0}" = 1 ]; then
  link_address="-Wl,-Ttext-segment=0x20000000"
fi
sys="$sdk/mipsel-buildroot-linux-gnu/sysroot"
tc="$sdk/opt/ext-toolchain/bin/mips-mti-linux-gnu-"
flags="-march=mips32r2 -mtune=74kc -mdspr2 -mfp32 -mhard-float -mlong-calls -EL --sysroot=$sys"
objects=()
for source in ra_lab.c ra_v1_nes.c ra_v1_snapshot.c ra_v1_buffer.c ra_v1_launch.c ra_v1_progress.c ra_v1_slots.c ra_v1_worker.c third-party/utf8proc/utf8proc.c \
  "$rc"/src/rcheevos/*.c "$rc"/src/rc_compat.c "$rc"/src/rc_util.c "$rc"/src/rhash/md5.c; do
  obj="$work/$(basename "$source" .c).o"
  "$tc"gcc $flags -D_GNU_SOURCE -Wall -Wextra -O2 -fdata-sections -ffunction-sections \
         -I$common -I"$rc/include" -I"$rc/src/rcheevos" -c "$source" -o "$obj"
  objects+=("$obj")
done
"$tc"ar rcs "$work/durable-runtime.a" "${objects[@]}"
make platform=sf3000 libpicofe/.patched
make -j4 -B -o libpicofe/.patched platform=sf3000 FROGUI_COMMON="$common" BIN="$bin" \
 CC="$tc"gcc SYSROOT="$sys" \
 CFLAGS="$flags -Wall -fdata-sections -ffunction-sections -I. -I$common -Ilibretro-common/include -I$sys/usr/include/SDL -D_GNU_SOURCE -D_REENTRANT -DPICO_HOME_DIR='\"/.picoarch/\"' -DCONTENT_DIR='\"/mnt/SDCARD/Roms\"' -DUSE_C_SCALER -DPLATFORM_SF3000 -O2 -DNDEBUG" \
 LDFLAGS="$flags $work/durable-runtime.a $sys/usr/lib/libcrypto.a -lc -ldl -lgcc -lm -lSDL -lpng16 -lz -Wl,--gc-sections -lpthread $link_address" "$bin"
