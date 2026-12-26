#!/usr/bin/env python3
"""Actual MIPS launch against K10 cartridges extended with an A-button gate."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
from zipfile import ZipFile

qemu, sysroot, work, cores, probes, reference = map(Path, sys.argv[1:])
card = work / 'sd'
base = card / 'cubegm/enhanced/ra'
assert not any(card.iterdir()), 'Use a fresh diagnostic workspace'


def encoded(obj):
    return json.dumps(obj, sort_keys=True, separators=(',', ':')).encode()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def cartridge(platform):
    rom = bytearray((probes / ('probe.' + platform)).read_bytes())
    if platform in ('gb', 'gbc'):
        # Poll active-low A and write an unlock marker in WRAM only on A.
        end = rom.index(bytes.fromhex('18fe'), 0x150)
        program = bytes.fromhex('3e10e000f000f000e60120f83e01ea05c018fe')
        rom[end:end + len(program)] = program
        rom[0x14e:0x150] = b'\0\0'
        struct.pack_into('>H', rom, 0x14e, sum(rom) & 65535)
    else:
        # Branch out of the K10 marker loop. Poll KEYINPUT and set IWRAM+4.
        struct.pack_into('<I', rom, 0xfc, 0xea0000bf)
        code = (0xe59f0020, 0xe1d010b0, 0xe3110001, 0x1afffffc,
                0xe59f0014, 0xe3a01001, 0xe5c01000, 0xeafffffe,
                0, 0, 0x04000130, 0x03000004)
        struct.pack_into('<12I', rom, 0x400, *code)
    return rom


with ZipFile(reference) as fixture:
    for name in fixture.namelist():
        if '/players/v1/' in name and name.endswith('.json'):
            write(card / name, fixture.read(name))
    metadata = next(name for name in fixture.namelist() if '/metadata/v1/' in name and name.endswith('.json'))
    badge = json.loads(fixture.read(metadata))['payload']['achievements'][0]['badge_sha256']
    asset = next(name for name in fixture.namelist() if name.endswith('/' + badge + '.png'))
    write(card / asset, fixture.read(asset))

for platform, console, core, condition in (
    ('gb', 4, 'gambatte', '0xHc005=1_0xH16000=hB2_0xHff80=h99'),
    ('gbc', 6, 'gambatte', '0xHc005=1_0xH16000=hB2_0xH10000=hD2_0xH15000=hD7'),
    ('gba', 5, 'vba_next', '0xH4=1_0xX8000=hEFCDAB90_0xH48000=hA5'),
):
    ext = platform
    physical = 'gbav' if console == 5 else platform
    locator = f'roms/{physical}/RA-Controller-Probe.{ext}'
    rom = cartridge(platform)
    write(card / locator, rom)
    game = f'74bdc460-25c2-478c-b729-16aad09d000{console}'
    content = {'console_id': console, 'method': 'raw-sha256-v1', 'sha256': digest(rom)}
    key = digest(encoded(content)) + '.json'
    namespace = 'diagnostic.r36sx-provider'
    name = platform + '-controller'
    achievement_set = {'namespace': namespace, 'set_id': name, 'revision': 1}
    definition = {'set': achievement_set, 'game_id': game, 'content': content,
                  'authorization': {'mode': 'original-local', 'license': 'CC0-1.0', 'provenance': 'RA-K10 probe with controller gate'},
                  'requires': {'provider': 'rcheevos', 'features': []},
                  'achievements': [{'id': 'press-a', 'condition': condition}]}
    write(base / 'definitions/v1' / namespace / name / '1' / key,
          encoded({'kind': 'definition', 'version': 1, 'payload': definition, 'sha256': digest(encoded(definition))}))
    write(base / 'identities/v1' / game / key, encoded({'kind': 'identity', 'version': 1, 'payload':
          {'game_id': game, 'content': content, 'platform': platform, 'rom_path': locator}}))
    write(base / 'metadata/v1' / game / namespace / name / '1.json', encoded({'kind': 'metadata',
          'version': 1, 'payload': {'set': achievement_set, 'game_id': game, 'source': 'original-local',
          'metadata_only': True, 'achievements': [{'id': 'press-a', 'title': 'Controller probe',
              'description': 'Press A with the expected RAM banks mapped.', 'points': 1, 'badge_sha256': badge}]}}))

    marker = card / 'RA-diagnostics-reports/measure-ra'
    for mode, measurement, expected in (('empty', 'on', 'empty'), ('mapped', 'on', 'new'),
                                      ('mapped', 'on', 'recovered'), ('mapped', 'off', 'baseline')):
        write(marker, measurement.encode())
        if measurement == 'off':
            # Baseline has the same game and controller sequence; it cannot publish.
            mode = 'baseline'

        run = subprocess.run([str(qemu), '-L', str(sysroot), str(work / 'launch-host'),
              str(cores / (core + '_libretro.so')), str(card / locator), mode],
              cwd=work, env={**os.environ, 'RA_TEST_STOCK': '1'}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60)
        print(platform, mode, run.stdout, flush=True)
        assert run.returncode == 0 and "core trust local-offline-v1" in run.stdout
        if measurement == 'off':
            assert 'launch evaluator active=0' in run.stdout and 'observed unlock' not in run.stdout
            (work / (platform + '-off.txt')).write_bytes(marker.with_name('last-ra-perf-off.txt').read_bytes())
            continue
        assert 'external package active' in run.stdout
        if mode == 'empty':
            assert 'observed unlock' not in run.stdout
        elif expected == 'recovered':
            assert 'recovered 1 durable unlocks' in run.stdout and 'observed unlock' not in run.stdout
        else:
            assert run.stdout.count('observed unlock press-a') == 1
            assert 'persistence press-a durable' in run.stdout
            assert 'launch notification' in run.stdout
            (work / (platform + '-on.txt')).write_bytes(marker.with_name('last-ra-perf-on.txt').read_bytes())
    snapshots = sorted((base / 'progress/v1').glob('*/*/a.json'))
    assert snapshots
    print('PASS', platform, flush=True)

marker.unlink()
