#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
: "${TOOLCHAIN:?set the SF3000 SDK path}"
: "${RA_V1_RCHEEVOS:?set pinned rcheevos source}"
export RA_V1_BIN="$root/picoarch_hi"
export RA_V1_HIGH=1
bash "$root/tools/build_ra_v1_device.sh" "$TOOLCHAIN" "$RA_V1_RCHEEVOS" "$root/out/ra-v1-picoarch_hi"
