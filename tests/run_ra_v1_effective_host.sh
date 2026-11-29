#!/usr/bin/env bash
set -euo pipefail
base=$(realpath "$1") # directory containing accepted host/lab_host.c and upstream dependencies
fixture=$(realpath "$2")
ssl=$(realpath "$3") # host include directory containing openssl/
root=$(cd "$(dirname "$0")/.." && pwd)
rc=( "$base"/upstream/rcheevos-fd57* )
core=( "$base"/upstream/libretro-fceumm-e611*/fceumm_libretro.so )
work=$(mktemp -d)
cd "$work"

python3 - "$fixture" "$base/host/lab_host.c" <<'PY'
import hashlib
import json
import pathlib
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as archive:
    def doc(directory):
        paths = [name for name in archive.namelist() if directory in name and name.endswith(".json")]
        assert len(paths) == 1
        return json.loads(archive.read(paths[0]))["payload"]
    definition = doc("/definitions/v1/")
    metadata = doc("/metadata/v1/")
    scope = doc("/progress/v1/")["scope"]
    archive.extractall("reference")
    raw = archive.read(next(name for name in archive.namelist() if name.endswith(".nes")))

assert sum(a["points"] for a in metadata["achievements"]) == 36
assert hashlib.sha256(raw).hexdigest() == definition["content"]["sha256"]
entries = {a["id"]: a["title"] for a in metadata["achievements"]}
lines = [
    "    {" + ", ".join(json.dumps(value, ensure_ascii=False) for value in
                          (a["id"], a["condition"], entries[a["id"]])) + ", false},"
    for a in sorted(definition["achievements"], key=lambda record: record["id"])
]
# Change an otherwise unused header byte to exercise a distinct full-path ROM.
variant = bytearray(raw)
variant[15] ^= 1
for name, rom in (("original", raw), ("variant", variant)):
    pathlib.Path(name + ".nes").write_bytes(rom)
    digest = hashlib.sha256(rom).hexdigest()
    pathlib.Path(name + ".def").write_text(
        "R36SX-LAB-DEF 1\nr36sx-lab\nNES\n" + digest + "\n" +
        "".join(a["condition"] + "\n" for a in definition["achievements"])
    )
canonical_scope = json.dumps(scope, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
source = pathlib.Path(sys.argv[2]).read_text()
source = source.replace('#include "ra_lab.h"', '''#include "ra_lab.h"
#include "ra_v1_nes.h"
#include "ra_v1_snapshot.h"
#include "ra_v1_progress.h"
static struct ra_v1_trigger definitions[] = {
''' + "\n".join(lines) + '''
};
static unsigned received;
static struct ra_v1_progress local_progress = {.directory = -1};
static const char scope_json[] = ''' + json.dumps(canonical_scope) + ''';
static void capture_slot(const char *slot, const char *copy) {
    assert(linkat(local_progress.directory, slot, local_progress.directory, copy, 0) == 0);
}
static bool capture_unlock(void *unused, const char *id) {
    (void)unused;
    unsigned bit = 1u << (id[0] - '1');
    assert(!(received & bit));
    received |= bit;
    if (local_progress.directory < 0) return true; /* Variant test sink. */
    assert(ra_v1_progress_unlock(&local_progress, id) == RA_V1_WRITE_DURABLE);
    if (local_progress.generation == 2) {
        capture_slot("a.json", "partial-a");
        capture_slot("b.json", "partial-b");
    }
    return true;
}''')
source = source.replace("size_t size = load_rom(argv[2]);", "(void)load_rom(argv[2]);")
start = source.index("    struct retro_game_info game =")
end = source.index("    ram = get_memory_data", start)
source = source[:start] + '''    struct ra_v1_snapshot snapshot;
    assert(ra_v1_snapshot_open(argv[2], &snapshot));
    assert(!strcmp(identity, snapshot.sha256));
    assert(write(snapshot.fd, "x", 1) == -1);
    struct retro_game_info game = {snapshot.path, NULL, 0, NULL};
    if (!load_game(&game)) die("Core rejected verified snapshot");
    const char *approved = "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8";
    unsigned features = RA_V1_BYTE | RA_V1_DELTA | RA_V1_HITCOUNT |
                        RA_V1_MEASURED | RA_V1_RESET_IF;
    assert(!ra_lab_open_v1("wrong-core", 2048, definitions, COUNT, features, capture_unlock, NULL));
    assert(!ra_lab_open_v1(approved, 2049, definitions, COUNT, features, capture_unlock, NULL));
    const char *ids[COUNT];
    for (size_t i = 0; i < COUNT; ++i) ids[i] = definitions[i].id;
    if (!strcmp(argv[2], "original.nes")) {
        assert(mkdir("progress", 0700) == 0);
        int directory = open("progress", O_DIRECTORY | O_RDONLY);
        assert(directory >= 0);
        assert(ra_v1_progress_create(&local_progress, directory, scope_json, ids, COUNT)
               == RA_V1_WRITE_DURABLE);
        capture_slot("a.json", "initial-a");
    }
    assert(ra_lab_open_v1(approved, get_memory_size(RETRO_MEMORY_SYSTEM_RAM),
                          definitions, COUNT, features, capture_unlock, NULL));
''' + source[end:]
source = source.replace("    ra_lab_close();\n    ram = NULL;", """    ra_lab_discontinuity();
    ra_lab_tick(ram, NES_RAM_SIZE);
    ra_lab_tick(ram, NES_RAM_SIZE - 1);
    assert(!ra_lab_active());
    ra_lab_close();
    ram = NULL;""")
source = source.replace("    unload_game();", '''    assert(received == 63);
    if (local_progress.directory >= 0) {
        assert(local_progress.generation == COUNT);
        close(local_progress.directory);
    }
    unload_game();
    ra_v1_snapshot_close(&snapshot);''')
pathlib.Path("effective-host.c").write_text(source)
PY

cc -g -O1 -Wall -Wextra -fsanitize=address,undefined -no-pie \
    -I"$ssl" -I"$root" -I"$root/libretro-common/include" -I"$root/libpicofe" \
    -I"$rc/include" -I"$rc/src/rhash" -DRA_LAB_HOST \
    effective-host.c "$root/ra_v1_snapshot.c" "$root/ra_v1_nes.c" "$root/ra_lab.c" \
    "$root/ra_v1_progress.c" "$root/ra_v1_slots.c" "$root/libpicofe/fonts.c" "$rc"/src/rcheevos/*.c "$rc"/src/rc_compat.c \
    "$rc"/src/rc_util.c "$rc"/src/rhash/*.c -lm -ldl -l:libcrypto.so.3 -o effective-host
export UBSAN_OPTIONS=halt_on_error=1
for rom in original variant; do
    ./effective-host "$core" "$rom.nes" "$rom.def" "$rom.progress"
done
printf 'Host evidence: %s\n' "$work"
