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
  -I. -Ilibretro-common/include -I"${RA_V1_ENHANCED_COMMON:-../FrogUI/common}" -I"$rc/include" -I"$rc/src/rcheevos" \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -O1 \
  tests/ra_v1_launch_host.c tests/ra_v1_storage_faults.c core.c content.c util.c cheat.c patch.c unzip.c \
  ra_v1_launch.c ra_v1_snapshot.c ra_v1_buffer.c ra_v1_nes.c ra_lab.c ra_v1_progress.c ra_v1_slots.c ra_v1_worker.c third-party/utf8proc/utf8proc.c \
  "$rc"/src/rcheevos/*.c "$rc"/src/rc_compat.c "$rc"/src/rc_util.c "$rc"/src/rhash/md5.c \
  "$sys/usr/lib/libcrypto.a" -Wl,--wrap=fsync,--wrap=write,--wrap=rc_runtime_do_frame,--wrap=ra_v1_snapshot_open -ldl -lm -lpthread -lz -lpng16 -o "$work/launch-host"
