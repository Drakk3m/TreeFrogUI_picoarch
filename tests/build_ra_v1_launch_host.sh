#!/usr/bin/env bash
set -euo pipefail
sdk=$1
work=$2
rc=$3
mkdir -p "$work/sd"
sys="$sdk/mipsel-buildroot-linux-gnu/sysroot"
tc="$sdk/opt/ext-toolchain/bin/mips-mti-linux-gnu-"
"$tc"gcc --sysroot="$sys" -march=mips32r2 -mabi=32 -mhard-float -EL \
  -D_GNU_SOURCE -DPLATFORM_SF3000 "-DRA_V1_SD_ROOT=\"$work/sd\"" \
  "-DLAB_DIR=\"$work/sd/cubegm/enhanced/ra/local/r36sx-lab\"" \
  -I. -Ilibretro-common/include -I../FrogUI/common -I"$rc/include" \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -O1 \
  tests/ra_v1_launch_host.c core.c content.c util.c cheat.c patch.c unzip.c \
  ra_v1_launch.c ra_v1_snapshot.c ra_v1_nes.c ra_lab.c \
  "$rc"/src/rcheevos/*.c "$rc"/src/rc_compat.c "$rc"/src/rc_util.c "$rc"/src/rhash/md5.c \
  "$sys/usr/lib/libcrypto.a" -ldl -lm -lpthread -lz -o "$work/launch-host"
