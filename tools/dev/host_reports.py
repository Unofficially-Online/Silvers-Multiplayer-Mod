"""Read what the players' launchers sent to the host (src/lockstep/launcher/hostreports.py, docs/NETPLAY.md "Players'
logs on the host's PC") and say in plain words what went wrong.

    python tools/dev/host_reports.py <event folder | the game's reports folder> [--x4 X4.exe] [--base K] [--no-explain]

An event folder (<game folder>/reports/<time>-desync-step16200/) holds one zip per player (slot<K>-<name>.zip). Each is
unpacked beside it (unpacked/<zip name>/, plain names only) and read:
- every player: its machine (CPU, cores, memory, GPU, X4 build, release) and what the record holds;
- a desync: the host's record (the lowest slot, or --base K) against each other player's with desync_explain.py (the
  first differing step, its digest part, the census's differing objects with their class and field, a likely cause);
- a stop, a crash, a failed start: the player's stop rows (SESSION_STOPPED reason= why=, PILOT_STOP_WHY, slot_refusal,
  slots_why) and its crash note;
- a speed table per player: the relay's PACE rows (how long it waited for each slot a step), HITCH rows held by it, the
  RATE rows' busy and frame times, the player's own STEP_HANG and DESYNC_RENDER rows.
Read only but for the unpacked copies (delete unpacked/ when done)."""
import argparse
import json
import lzma
import re
import subprocess
import sys
import zipfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
RECORD = re.compile(r'slot(\d+)-(.+?)\.zip$')
STOP_ROW = re.compile(r'SESSION_STOPPED|PILOT_STOP_WHY|slot_refusal=|slots_why=|NATIVE_GATE STOP\b|NATIVE_GATE CRASH')
PACE = re.compile(r'NATIVE_GATE PACE .*?held=(\S+)')
HITCH = re.compile(r'NATIVE_GATE HITCH .*?gap_ms=(\d+).*?held_by=(\d+)')
RATE = re.compile(r'NATIVE_GATE RATE .*?hz=(\S+) .*?slot=(\d+) busy_ms=([\d.]+) frame_ms=([\d.]+)')
HANG = re.compile(r'NATIVE_GATE STEP_HANG\b')
RENDER = re.compile(r'DESYNC_RENDER .*?fps=([\d.]+)')
TEXT = ('.log', '.txt', '.json')


def safe_name(name):
    parts = name.replace('\\', '/').split('/')
    return bool(name) and not name.startswith(('/', '\\')) and ':' not in name and '..' not in parts


def unpack(path, into):
    """The record's files under `into` (plain relative names only); its *.xz logs unpacked beside them."""
    into.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path) as archive:
        for info in archive.infolist():
            if info.is_dir() or not safe_name(info.filename):
                continue
            target = into / info.filename
            target.parent.mkdir(parents=True, exist_ok=True)
            data = archive.read(info)
            if target.name.endswith('.xz'):
                try:
                    data = lzma.decompress(data)
                    target = target.with_name(target.name[:-3])
                except lzma.LZMAError:
                    pass
            target.write_bytes(data)
    return into


def client_folder(root):
    """The folder of the record's X4 client: the one with its census records, else with its X4 log."""
    census = sorted(root.rglob('x4lan-census-*.txt'))
    if census:
        return census[0].parent
    logs = sorted(root.rglob('engine-output*.log'))
    return logs[0].parent if logs else root


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return {}


def machine_line(machine):
    hardware = machine.get('hardware') or {}
    cpu = hardware.get('cpu') or {}
    memory = hardware.get('memory') or {}
    gpus = ', '.join(str(gpu.get('name') or gpu.get('description') or '?') for gpu in hardware.get('gpus') or []
                     if isinstance(gpu, dict)) or '?'
    x4 = (machine.get('x4') or {}).get('log') or {}
    ram = f'{int(memory["total_mb"]) / 1024:.0f} GB' if memory.get('total_mb') else '? GB'
    return (f'{cpu.get("brand") or "?"} ({cpu.get("physical_cores") or "?"} cores / {cpu.get("logical_cpus") or "?"} '
            f'threads), {ram}, GPU {gpus}, X4 {x4.get("x4_build") or "?"}, release '
            f'{(machine.get("mod") or {}).get("release") or "?"}')


def text_files(root):
    return [path for path in sorted(root.rglob('*')) if path.is_file() and path.suffix in TEXT]


class Record:
    def __init__(self, path, unpacked):
        found = RECORD.search(path.name)
        self.path = path
        self.slot = int(found.group(1)) if found else 0
        self.name = found.group(2) if found else path.stem
        self.root = unpack(path, unpacked / path.stem)
        self.about = read_json(self.root / 'report.json')
        self.machine = read_json(self.root / 'machine.json')
        self.client = client_folder(self.root)

    def rows(self, pattern):
        out = []
        for path in text_files(self.root):
            if path.name == 'summary.json':   # the report's summary repeats some rows (reportsummary.py): counted once
                continue
            try:
                with path.open(encoding='utf-8', errors='replace') as handle:
                    out.extend((path, line.rstrip()) for line in handle if pattern.search(line))
            except OSError:
                continue
        return out


def speed_table(records):
    """Per slot: the relay's mean hold for it (PACE held=), the hitches held by it, its last RATE busy / frame times,
    its own step hangs and its frame rate at a split."""
    held, hitches, rate = defaultdict(list), defaultdict(int), {}
    seen_relay = set()
    for record in records:
        for path, line in record.rows(re.compile(r'NATIVE_GATE (PACE|HITCH|RATE) ')):
            if path.name == 'relay.log' and (path.stat().st_size, line) in seen_relay:
                continue   # the same relay log in two records
            seen_relay.add((path.stat().st_size, line))
            pace = PACE.search(line)
            if pace:
                for item in pace.group(1).split(','):
                    slot, _, value = item.partition(':')
                    ms, _, count = value.partition('/')
                    if slot.isdigit() and count.isdigit() and int(count):
                        held[int(slot)].append(float(ms) / int(count))
            hitch = HITCH.search(line)
            if hitch:
                hitches[int(hitch.group(2))] += 1
            found = RATE.search(line)
            if found:
                rate[int(found.group(2))] = (found.group(3), found.group(4), found.group(1))
    lines = ['  slot  player            relay waited (ms/step)  hitches  busy ms  frame ms  step hangs  fps at split']
    for record in sorted(records, key=lambda item: item.slot):
        slot = record.slot
        wait = f'{sum(held[slot]) / len(held[slot]):.1f}' if held.get(slot) else '-'
        busy, frame, _hz = rate.get(slot, ('-', '-', '-'))
        hangs = len(record.rows(HANG))
        fps = [found.group(1) for _path, line in record.rows(RENDER) for found in [RENDER.search(line)] if found]
        lines.append(f'  {slot:<5} {record.name[:16]:<17} {wait:>22}  {hitches.get(slot, 0):>7}  {busy:>7}  {frame:>8}  '
                     f'{hangs:>10}  {fps[-1] if fps else "-":>12}')
    return lines


def explain(base, other, x4=None):
    command = [sys.executable, str(HERE / 'desync_explain.py'), str(base.client), str(other.client)]
    if x4:
        command += ['--x4', str(x4)]
    done = subprocess.run(command, capture_output=True, text=True, timeout=600)
    return (done.stdout or '') + (done.stderr[-2000:] if done.returncode else '')


def read_event(folder, x4=None, base_slot=None, run_explain=True, out=print):
    zips = sorted(path for path in folder.glob('slot*.zip'))
    if not zips:
        return False
    unpacked = folder / 'unpacked'
    records = [Record(path, unpacked) for path in zips]
    kind = re.search(r'-(desync|stop|crash|error|end)\b', folder.name)
    kind = kind.group(1) if kind else (records[0].about.get('kind') or '?')
    step = re.search(r'-step(\d+)', folder.name)
    out(f'== {folder.name}: {kind}' + (f' at step {int(step.group(1)):,}' if step else '') + f', {len(records)} record(s)')
    for record in records:
        size = record.path.stat().st_size / (1 << 20)
        out(f'  player {record.slot} ({record.name}): {size:.1f} MB; {machine_line(record.machine)}')
    if kind == 'desync' and len(records) > 1 and run_explain:
        base = next((record for record in records if record.slot == base_slot), None) or min(records, key=lambda r: r.slot)
        for other in records:
            if other is base:
                continue
            out(f'-- player {base.slot} against player {other.slot} (desync_explain.py):')
            for line in explain(base, other, x4).splitlines():
                out('   ' + line)
    for record in records:
        rows = record.rows(STOP_ROW)
        crash = [line for _path, line in rows if 'CRASH' in line]
        stops = [line for _path, line in rows if 'CRASH' not in line]
        if stops or crash or kind in ('stop', 'crash', 'error'):
            out(f'-- player {record.slot} ({record.name}): its stop rows' + ('' if stops or crash else ': none found'))
            for line in (stops + crash)[-14:]:
                out('   ' + line[-300:])
    out('-- speed per player:')
    for line in speed_table(records):
        out(line)
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('folder', type=Path, help="an event folder, or the game's reports folder (every event in it)")
    parser.add_argument('--x4', type=Path, help="an X4.exe of the game's build: the census types' class names")
    parser.add_argument('--base', type=int, help="the slot whose record the others' are compared with (default: the lowest)")
    parser.add_argument('--no-explain', action='store_true', help='skip desync_explain.py')
    args = parser.parse_args(argv)
    folders = [args.folder] if list(args.folder.glob('slot*.zip')) else sorted(
        path for path in args.folder.iterdir() if path.is_dir() and path.name not in ('unpacked', '.incoming'))
    found = False
    for folder in folders:
        found = read_event(folder, args.x4, args.base, not args.no_explain) or found
    if not found:
        print(f'{args.folder}: no players\' records (slot<K>-<name>.zip) in it')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
