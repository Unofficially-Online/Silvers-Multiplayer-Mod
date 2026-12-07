#!/usr/bin/env python3
"""Who held the steps of a relay game, and why (docs/NETPLAY.md "Hitches").

    python tools/dev/relay_hitches.py RUN [--log SLOT=engine-output.log ...] [--anchor TICK=HH:MM:SS.s]
                                          [--min-ms 500] [--pace-s 60] [--json]

RUN is a relay's files: a folder (a fetched G-<game> folder, its relay/ folder, a run folder) or one file of it, the
input journal (native-inputs.jsonl, .gz too) or the full report (native-barrier.json, .xz too; a light checkpoint has
no history: its journal is needed). Every released tick's release time and each slot's report arrival are walked as the
relay's own HITCH and PACE rows do (native_gate_relay.PaceWatch), for games whose relay had no such rows too.

Each hitch (a release --min-ms or more after the one before) is named:
  kind relay  the relay itself was busy (its RELAY BUSY row, or every report read at once after the gap);
       every  every slot came late: every PC paused at the same tick;
       slot   the slot(s) in held_by came late.
and, given the X4 logs (--log SLOT=PATH, each slot's engine-output.log), the cause found there: a save of that tick
(PERIODIC_SAVE, MILESTONE_SAVE, PLAYER_SAVE: its ms on each PC) and each held_by slot's step busy time (RENDER_MIDSTEP
busy_us, busy_mean_us) at the tick. The relay's log (relay.log, found next to the journal) adds its STALL and
RELAY BUSY rows. --anchor maps the relay's clock to the time of day of one tick (e.g. a save's time in a launcher.log).
Reads only; no addresses or names are printed."""
import argparse
import gzip
import json
import lzma
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_gate_relay import PaceWatch, journal_files  # noqa: E402

SAVE = re.compile(r'NATIVE_GATE (PERIODIC_SAVE|MILESTONE_SAVE|PLAYER_SAVE) saved (?:name=(\S+) )?tick=(\d+) .*?\bms=(\d+)')
MIDSTEP = re.compile(r'NATIVE_GATE RENDER_MIDSTEP tick=(\d+) .*?\bbusy_us=(\d+) busy_mean_us=(\d+)')
STALL = re.compile(r'NATIVE_GATE STALL slot=(\d+) tick=(\d+) waited_ms=(\d+)')
BUSY = re.compile(r'NATIVE_GATE RELAY BUSY what=(\S+) .*?ms=(\d+) released=(-?\d+)')
SAVE_TICKS = 3          # a save of tick T holds the release of T..T+SAVE_TICKS
HZ = 30
OLD_CHECKPOINT_S = 60   # a relay without RELAY BUSY rows (0.25.2 and before) rewrote its whole report every 60 s
PHASE_S = 0.35          # a hitch starting within this of a whole number of those periods after a relay hitch is one too


def open_text(path):
    return gzip.open(path, 'rt', encoding='utf-8', errors='replace') if path.suffix == '.gz' else \
        path.open(encoding='utf-8', errors='replace')


def find_files(run):
    """(journal or report, relay.log or None) of a relay's files."""
    run = Path(run)
    if run.is_file():
        log = run.with_name('relay.log')
        return run, log if log.is_file() else None
    for folder in (run, run / 'relay', *sorted(run.glob('runs/*'))):
        for name in ('native-inputs.jsonl', 'native-inputs.jsonl.gz', 'native-barrier.json', 'native-barrier.json.xz'):
            if (folder / name).is_file():
                log = folder / 'relay.log'
                return folder / name, log if log.is_file() else None
    raise SystemExit(f'relay_hitches: no native-inputs.jsonl(.gz) or native-barrier.json in {run}')


def releases(path):
    """(tick, released_at, {slot: arrived}) of every released tick, in order, and the tick rate."""
    if path.name.startswith('native-inputs'):
        rows = {}
        for part in journal_files(path) if path.name == 'native-inputs.jsonl' else [path]:   # a long game's later parts too
            with open_text(part) as lines:
                for line in lines:
                    try:
                        row = json.loads(line)
                    except ValueError:
                        continue                    # the last line of a relay that was killed while writing
                    tick = int(row['tick'])
                    rows[tick] = (tick, row.get('released_at'), {int(s): at for s, at in (row.get('arrived') or {}).items()})
        return [rows[tick] for tick in sorted(rows)], HZ
    with open_text(path) as text:
        data = json.load(text)
    if (data.get('checkpoint') or {}).get('light') or 'released_at' not in data:
        raise SystemExit(f'relay_hitches: {path.name} is a light checkpoint (no per-tick history): give the input journal')
    arrived = data.get('arrived') or {}
    rows = [(int(t), at, {int(s): v for s, v in (arrived.get(t) or {}).items()})
            for t, at in data['released_at'].items()]
    return sorted(rows), int(data.get('tick_hz') or HZ)


def release_times(run):
    """{tick: released_at} of a run folder's relay: native-barrier.json's when it is the full report, else the input
    journal's (native-inputs.jsonl[.gz] beside it). A journaled relay's report is a light checkpoint until its end, and
    a relay killed before its end (the launcher's on Windows: taskkill) never writes the full one."""
    run = Path(run)
    report = run / 'native-barrier.json'
    try:
        data = json.loads(report.read_text(encoding='utf-8'))
    except (OSError, ValueError):
        data = {}
    if data.get('released_at'):
        return {int(t): at for t, at in data['released_at'].items()}
    for name in ('native-inputs.jsonl', 'native-inputs.jsonl.gz'):
        if (run / name).is_file():
            rows, _ = releases(run / name)
            return {tick: at for tick, at, _ in rows if at is not None}
    return {}


def read_relay_log(path):
    stalls, busy = {}, []
    if path is None:
        return stalls, busy
    with open_text(path) as lines:
        for line in lines:
            match = STALL.search(line)
            if match:
                stalls.setdefault(int(match[2]), []).append((int(match[1]), int(match[3])))
                continue
            match = BUSY.search(line)
            if match:
                busy.append((int(match[3]), match[1], int(match[2])))
    return stalls, busy


def read_x4_log(path):
    """(saves [(tick, kind, name, ms)], midstep [(tick, busy_us, busy_mean_us)]) of one slot's engine-output.log."""
    saves, midstep = [], []
    with open_text(Path(path)) as lines:
        for line in lines:
            if 'NATIVE_GATE' not in line:
                continue
            match = SAVE.search(line)
            if match:
                saves.append((int(match[3]), match[1], match[2], int(match[4])))
                continue
            match = MIDSTEP.search(line)
            if match:
                midstep.append((int(match[1]), int(match[2]), int(match[3])))
    return saves, midstep


def clock(seconds):
    seconds %= 86400
    return f'{int(seconds // 3600):02d}:{int(seconds % 3600 // 60):02d}:{seconds % 60:04.1f}'


def parse_anchor(text):
    tick, _, at = text.partition('=')
    parts = [float(p) for p in at.split(':')]
    while len(parts) < 3:
        parts.insert(0, 0.0)
    return int(tick), parts[0]*3600 + parts[1]*60 + parts[2]


def causes(record, logs, stalls, busy):
    """What the slots' logs and the relay's log say of one hitch."""
    tick, said = record['tick'], []
    for slot, (saves, midstep) in sorted(logs.items()):
        for at, kind, name, ms in saves:
            if at <= tick <= at + SAVE_TICKS:
                said.append(f's{slot} {kind}{"(" + name + ")" if name else ""} {ms} ms')
    for slot, (saves, midstep) in sorted(logs.items()):
        if slot in record['held_by'] and midstep:
            near = [row for row in midstep if row[0] <= tick]
            if near and near[-1][2]:
                _, busy_us, mean_us = near[-1]
                said.append(f's{slot} step busy {busy_us/1000:.0f} ms (mean {mean_us/1000:.0f})')
    for slot, waited in stalls.get(tick, []):
        said.append(f'STALL s{slot} {waited} ms')
    for released, what, ms in busy:
        if tick - 2 <= released + 1 <= tick + 1:
            said.append(f'relay busy ({what}) {ms} ms')
    if record.get('phase'):
        said.append(f"relay: at the old relay's {OLD_CHECKPOINT_S} s report write (in step with its other hitches); "
                    'the late report waited in its queue')
    elif record['kind'] == 'relay' and not any(text.startswith('relay busy') for text in said):
        said.append('relay: the late reports were read together after the gap (its loop was busy: before 0.25.3 the '
                    'report write)')
    return said


def old_checkpoint_phase(hitches):
    """An old relay (no RELAY BUSY rows) wrote its report every OLD_CHECKPOINT_S on its loop: a reader saw it only as
    every late report read at once (kind relay). A one-slot hitch in step with those is the same write with only the
    slowest slot's report still outstanding: marked relay, phase=True."""
    certain = [h['at'] for h in hitches if h['kind'] == 'relay']
    if len(certain) < 2:
        return
    for hitch in hitches:
        if hitch['kind'] != 'slot':
            continue
        for at in certain:
            periods = (hitch['at'] - at) / OLD_CHECKPOINT_S
            if round(periods) != 0 and abs(periods - round(periods)) * OLD_CHECKPOINT_S <= PHASE_S:
                hitch['kind'], hitch['phase'] = 'relay', True
                break


def analyse(run, logs=(), anchor=None, min_ms=500, pace_s=60.0):
    path, relay_log = find_files(run)
    rows, hz = releases(path)
    watch = PaceWatch(hz, hitch_s=min_ms/1000, pace_s=pace_s, keep=True)
    for tick, released, arrived in rows:
        watch.feed(tick, released, arrived)
    watch.flush()
    stalls, busy = read_relay_log(relay_log)
    x4 = {int(slot): read_x4_log(p) for slot, p in logs}
    offset = None
    if anchor is not None:
        at = dict((tick, released) for tick, released, _ in rows).get(anchor[0])
        if at is None:
            raise SystemExit(f'relay_hitches: tick {anchor[0]} was not released')
        offset = anchor[1] - at
    if not busy:
        old_checkpoint_phase([r for r in watch.records if r['what'] == 'hitch'])
    first = rows[0][1] if rows else 0.0
    for record in watch.records:
        record['t'] = round(record['at'] - first, 3)
        if offset is not None:
            record['clock'] = clock(record['at'] + offset)
        if record['what'] == 'hitch':
            record['causes'] = causes(record, x4, stalls, busy)
    return {'source': path.name, 'ticks': len(rows), 'tick_hz': hz, 'records': watch.records}


def text_rows(result):
    out = [f'{result["source"]}: {result["ticks"]} released ticks']
    for record in result['records']:
        when = record.get('clock') or f'+{int(record["t"] // 60)}:{record["t"] % 60:04.1f}'
        if record['what'] == 'hitch':
            late = ','.join(f'{slot}:{ms:+d}' for slot, ms in sorted(record['late_ms'].items()))
            out.append(f'HITCH {when} tick={record["tick"]} gap_ms={record["gap_ms"]} kind={record["kind"]} '
                       f'held_by={",".join(map(str, record["held_by"])) or "-"} late={late}'
                       + (f'  <- {"; ".join(record["causes"])}' if record['causes'] else ''))
        else:
            held = ','.join(f'{slot}:{ms}' for slot, ms in sorted(record['held_ms'].items())) or '-'
            out.append(f'PACE  {when} from={record["tick"]} steps_per_s={record["steps_per_s"]} p50_ms={record["p50_ms"]} '
                       f'p99_ms={record["p99_ms"]} max_ms={record["max_ms"]} slips={record["slips"][0]}/{record["slips"][1]} '
                       f'held_ms={held}')
    return out


def main(argv=None, out=print):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('run', type=Path)
    p.add_argument('--log', action='append', default=[], metavar='SLOT=PATH', help="a slot's engine-output.log")
    p.add_argument('--anchor', type=parse_anchor, metavar='TICK=HH:MM:SS', help='the time of day at which TICK was released')
    p.add_argument('--min-ms', type=float, default=500)
    p.add_argument('--pace-s', type=float, default=60.0)
    p.add_argument('--json', action='store_true')
    args = p.parse_args(argv)
    logs = []
    for item in args.log:
        slot, _, path = item.partition('=')
        if not slot.isdigit() or not path:
            p.error(f'--log {item}: SLOT=PATH')
        logs.append((int(slot), Path(path)))
    result = analyse(args.run, logs, args.anchor, args.min_ms, args.pace_s)
    if args.json:
        out(json.dumps(result, indent=1))
    else:
        for line in text_rows(result):
            out(line)
    return 0


if __name__ == '__main__':
    sys.exit(main())
