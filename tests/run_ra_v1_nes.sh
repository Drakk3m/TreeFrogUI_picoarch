#!/usr/bin/env bash
set -euo pipefail
: "usage: $0 /path/to/pinned/rcheevos /path/to/contract/reference-sd.zip"
rc=$1
fixture=$2
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -f -- "$tmp/check"; rmdir -- "$tmp"' EXIT

cc -std=c99 -D_POSIX_C_SOURCE=200809L -g -O1 -Wall -Wextra \
   -fsanitize=address,undefined -no-pie \
   -I"$root" -I"$rc/include" -I"$rc/src/rcheevos" "$root/tests/ra_v1_nes_test.c" "$root/ra_v1_nes.c" "$root/ra_lab.c" \
   "$rc"/src/rcheevos/*.c "$rc"/src/rc_compat.c "$rc"/src/rc_util.c \
   "$rc"/src/rhash/md5.c -lm -pthread -lcrypto -o "$tmp/check"

UBSAN_OPTIONS=halt_on_error=1 python3 - "$fixture" "$tmp/check" <<'PY'
import json
import subprocess
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as archive:
    definitions = [name for name in archive.namelist()
                   if "/definitions/v1/" in name and name.endswith(".json")]
    assert len(definitions) == 1
    payload = json.loads(archive.read(definitions[0]))["payload"]
    conditions = [achievement["condition"] for achievement in payload["achievements"]]
    assert len(conditions) == 6
    subprocess.run([sys.argv[2], *conditions], check=True)
PY
