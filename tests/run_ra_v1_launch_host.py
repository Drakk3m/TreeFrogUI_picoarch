#!/usr/bin/env python3
"""Exercise the product content loader against the approved MIPS FCEUmm under QEMU."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

qemu, sysroot, work, core, fixtures = (Path(x).resolve() for x in sys.argv[1:6])
sanitized = Path(sys.argv[6]).resolve() if len(sys.argv) > 6 else None
archive_path = fixtures / "reference-sd.zip"
lab = "roms/FC/r36sx_achievement_lab.nes"
cases = {x["name"]: x for x in json.loads((fixtures / "cases.json").read_text())}
sd = work / "sd"
assert sd.is_dir() and not any(sd.iterdir()), "Use a fresh test directory"
with ZipFile(archive_path) as z:
    baseline = {name: z.read(name) for name in z.namelist() if not name.endswith("/")}
definition = next(name for name in baseline if "/definitions/" in name)
selection = next(name for name in baseline if name.endswith("players/v1/selected.json"))


def make_case(name):
    files = dict(baseline)
    core_path = core
    rom = lab
    if name in cases:
        case = cases[name]
        for path in case["remove"]:
            del files[path]
        for dst, src in case["replace"].items():
            files[dst] = (fixtures / src).read_bytes()
    if name == "second-game-uncompiled":
        rom = "roms/FC/contract-second-game.nes"
    if name == "duplicate-key":
        files[selection] = files[selection].replace(b'"version": 1', b'"version": 1, "version": 1')
    if name == "corrupt-highest":
        files[definition.replace("/1/", "/2/")] = b"corrupted"
    if name == "invalid-profile":
        files[selection] = b'{"kind":"selection","version":1,"payload":{"profile_id":"not-a-uuid"}}'
    if name == "ambiguous":
        data = json.loads(files[definition])
        data["payload"]["set"]["set_id"] = "other-set"
        canonical = json.dumps(data["payload"], sort_keys=True, separators=(",", ":")).encode()
        data["sha256"] = hashlib.sha256(canonical).hexdigest()
        files[definition.replace("/nes-laboratory/", "/other-set/")] = json.dumps(data).encode()
    if name == "wrong-core":
        core_path = work / "other" / core.name
        core_path.parent.mkdir(exist_ok=True)
        core_path.write_bytes(core.read_bytes() + b"\x00")
    if name == "legacy":
        del files[definition]
        prefix = "cubegm/enhanced/ra/local/r36sx-lab/"
        files[prefix + "lab.def"] = (fixtures / "legacy-lab.def").read_bytes()
    if name == "original-no-ra-data":
        files = {lab: baseline[lab]}
    return files, core_path, rom


for name in ("original", "second-game-uncompiled", "wrong-rom", "wrong-core",
             "missing-definition", "invalid-profile", "ambiguous", "invalid-condition",
             "original-no-ra-data", "duplicate-key", "corrupt-highest", "legacy"):
    files, binary, rom = make_case(name)
    with TemporaryDirectory(dir=work, prefix="case-") as temp:
        staging = Path(temp) / "sd"
        staging.mkdir()
        for path, data in files.items():
            p = staging / path
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
        sd.rmdir()
        staging.rename(sd)
        try:
            result = subprocess.run([str(qemu), "-L", str(sysroot), str(work / "launch-host"),
                                     str(binary), str(sd / rom)], capture_output=True,
                                    text=True, timeout=60)
            trace = result.stdout + result.stderr
            print(f"\n{name}\n{trace}", flush=True)
            assert result.returncode == 0 and "launch gameplay advanced normally" in trace
            if name == "original":
                assert trace.count("observed unlock ") == 6
            if name in ("original", "second-game-uncompiled"):
                assert "external package active" in trace and "RA-LAB: loaded" not in trace
            elif name == "legacy":
                assert "RA-LAB: loaded" in trace and trace.count("[local saved]") == 6
            else:
                assert "launch evaluator active=0" in trace and "observed unlock " not in trace
            if sanitized and name != "wrong-core":
                expect = "accept" if name in ("original", "second-game-uncompiled") else "reject"
                subprocess.run([str(sanitized), str(sd), str(sd / rom), expect], check=True)
            print(f"PASS {name}", flush=True)
        finally:
            sd.rename(staging)
            sd.mkdir()
