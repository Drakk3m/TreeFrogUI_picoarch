#!/usr/bin/env python3
"""Run real QEMU launches against one persistent SD root and inspect writer output."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from zipfile import ZipFile

qemu, sysroot, work, core, fixture, checker = map(lambda x: Path(x).resolve(), sys.argv[1:])
sd = work / "sd"
assert sd.is_dir() and not any(sd.iterdir())
with ZipFile(fixture / "reference-sd.zip") as z:
    z.extractall(sd)
root = sd / "cubegm/enhanced/ra"
initial = next((root / "progress/v1").glob("*/*/a.json"))
scope_dir = initial.parent
initial.unlink()
rom = sd / "roms/FC/r36sx_achievement_lab.nes"
validator = fixture.parent / "tools/validate.py"


def run(mode, *, content=rom, fault=None):
    environment = dict(os.environ)
    if fault:
        environment["RA_TEST_STORAGE"] = fault
    p = subprocess.run([str(qemu), "-L", str(sysroot), str(work / "launch-host"),
                        str(core), str(content), mode], text=True, capture_output=True, timeout=60, env=environment)
    print(p.stdout + p.stderr, flush=True)
    assert p.returncode == 0
    assert "external package active" in p.stderr
    return p.stdout + p.stderr


def verify(count):
    result = subprocess.check_output([sys.executable, str(validator), str(sd), "--checker",
                                      str(checker)], text=True)
    print(result.rstrip(), flush=True)
    assert f"{count} distinct durable unlocks" in result


def retain(phase):
    destination = work / "evidence" / phase / scope_dir.relative_to(sd)
    destination.mkdir(parents=True)
    for source in scope_dir.glob("*.json"):
        shutil.copyfile(source, destination / source.name)


def collect():
    events = {}
    for slot in ("a.json", "b.json"):
        path = scope_dir / slot
        if path.is_file():
            data = json.loads(path.read_bytes())["payload"]
            events.update({event["achievement_id"]: event for event in data["events"]})
    return events


for fault, expected in (("full", "unsaved"), ("read-only", "unsaved"),
                        ("early-sync", "unsaved"), ("final-sync", "uncertain")):
    with ZipFile(fixture / "reference-sd.zip") as z:
        initial.write_bytes(z.read(initial.relative_to(sd).as_posix()))
    trace = run("full", fault=fault)
    assert expected in trace
    for name in ("a.json", "b.json"):
        (scope_dir / name).unlink(missing_ok=True)
trace = run("empty")
assert "initialized durable empty scope" in trace
verify(0)
retain("initial")
trace = run("partial")
assert trace.count("RA-V1: persistence ") == 2 and trace.count(" durable") >= 2 and len(collect()) == 2 and "audible PCM" in trace
verify(2)
retain("partial")
trace = run("restore")
assert trace.count("RA-V1: persistence ") == 4 and len(collect()) == 6
verify(6)
retain("full")
trace = run("full")
assert "RA-V1: persistence " not in trace
verify(6)
slots = tuple(scope_dir / name for name in ("a.json", "b.json"))
backups = tuple(path.read_bytes() for path in slots)
preserved, damaged = sorted(slots, key=lambda p: json.loads(p.read_bytes())["payload"]["generation"],
                            reverse=True)
damaged.write_bytes(b"incomplete")
(scope_dir / ".write-unfinished").write_bytes(b"garbage")
trace = run("full")
assert "RA-V1: persistence " not in trace
for path, data in zip(slots, backups):
    path.write_bytes(data)
verify(6)


def encode(payload):
    canonical = json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()
    return json.dumps({"kind": "progress", "version": 1, "payload": payload,
                       "sha256": hashlib.sha256(canonical).hexdigest()}).encode()


a, b = (json.loads(data)["payload"] for data in backups)
a["generation"] = b["generation"] = 20
events = list(collect().values())
a["events"] = events[:2]
b["events"] = events[1:3]
a["events"][1] = dict(a["events"][1], timestamp_status="trusted", unlocked_at=1700000000)
b["events"][0] = dict(b["events"][0], timestamp_status="trusted", unlocked_at=1700000100)
for path, data in zip(slots, (encode(a), encode(b))):
    path.write_bytes(data)
trace = run("full")
assert trace.count("RA-V1: persistence ") == 3 and len(collect()) == 6
assert "same-generation progress conflict merged" in trace
assert 1700000000 in [event.get("unlocked_at") for event in collect().values()]
verify(6)
bad = json.loads(slots[0].read_bytes())["payload"]
bad["scope"]["profile_id"] = "deadbeef-dead-4eef-8ead-deadbeefdead"
slots[0].write_bytes(encode(bad))
trace = run("full")
assert "corrupt" in trace or "invalid" in trace
for path, data in zip(slots, backups):
    path.write_bytes(data)
case = next(item for item in json.loads((fixture / "cases.json").read_text())
            if item["name"] == "second-game-uncompiled")
for dst, src in case["replace"].items():
    path = sd / dst
    path.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(fixture / src, path)
second = sd / "roms/FC/contract-second-game.nes"
trace = run("partial", content=second)
assert "RA-V1: persistence " in trace
assert "RA-V1: persistence " not in run("partial", content=second)
assert len(list((root / "progress/v1").glob("*/*/a.json"))) == 2
print("PASS integrated restart, recovery, conflict, discontinuity and independent scope")
