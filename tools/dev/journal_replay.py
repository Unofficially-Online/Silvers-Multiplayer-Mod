"""Journal replay of a played game (docs/LAUNCHER.md "Journal replay of a live game"): the files and the command line.

    python tools/dev/journal_replay.py prepare RUN SESSION OUT [--dll DLL] [--ui FILE ...] [--set 'X4LAN_CONFIG.key = value' ...]

RUN is the game's run folder (relay.log with its PLAN line, native-inputs.jsonl), SESSION the kit's session folder the game
was hosted or continued from (overlay/, session-save.xml.gz). OUT gets a copy of the overlay (the gate DLL swapped with
--dll, each --ui file put over the overlay's ui/ file of its name (a newer probe or defaults: a test op of a later tree),
the --set lines appended to ui/config.lua.append, x4lane-manifest.json written again), the snapshot, the journal
and replay.json (the recorded plan, the players, the last tick). It prints the x4ls play line, which needs
X4LAN_REPLAY_INPUTS=1 in the environment of X4. The originals are only read."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

PLAN = re.compile(r'NATIVE_GATE PLAN epoch=1 k=(\d+) lag=\d+ pilot_delay=(\d+)')


def recorded_plan(relay_log):
    """(k, pilot) of the game's first plan, from its relay log."""
    for line in Path(relay_log).read_text(encoding='utf-8', errors='replace').splitlines():
        m = PLAN.search(line)
        if m:
            return int(m.group(1)), int(m.group(2))
    raise SystemExit(f'{relay_log}: no PLAN line (not a protocol 5 game)')


def journal_shape(journal):
    """(players, last tick) of an input journal."""
    players, last = 0, -1
    with open(journal, encoding='ascii') as lines:
        for line in lines:
            if line.strip():
                row = json.loads(line)
                players = max(players, max(int(k) for k in row['rows']))
                last = max(last, int(row['tick']))
    return players, last


def write_manifest(overlay):
    manifest = {p.relative_to(overlay).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in sorted(Path(overlay).rglob('*')) if p.is_file() and p.name != 'x4lane-manifest.json'}
    (Path(overlay) / 'x4lane-manifest.json').write_text(json.dumps(manifest, indent=1, sort_keys=True))
    return manifest


def prepare(run, session, out, dll=None, sets=(), ui=()):
    run, session, out = Path(run), Path(session), Path(out)
    for need in (run / 'relay.log', run / 'native-inputs.jsonl', session / 'overlay', session / 'session-save.xml.gz'):
        if not need.exists():
            raise SystemExit(f'{need} missing')
    if out.exists():
        raise SystemExit(f'{out} exists')
    k, pilot = recorded_plan(run / 'relay.log')
    players, last = journal_shape(run / 'native-inputs.jsonl')
    out.mkdir(parents=True)
    shutil.copytree(session / 'overlay', out / 'overlay')
    shutil.copy2(session / 'session-save.xml.gz', out / 'session-save.xml.gz')
    shutil.copy2(run / 'native-inputs.jsonl', out / 'journal.jsonl')
    shutil.copy2(run / 'relay.log', out / 'recorded-relay.log')
    if dll:
        shutil.copy2(dll, out / 'overlay' / 'native' / 'x4lan_gate_64.dll')
    for path in ui:
        target = out / 'overlay' / 'ui' / Path(path).name
        if not target.exists():
            raise SystemExit(f'{target}: the overlay has no ui file of that name')
        shutil.copy2(path, target)
    if sets:
        config = out / 'overlay' / 'ui' / 'config.lua.append'
        text = config.read_text(encoding='utf-8')
        text += ('' if text.endswith('\n') else '\n') + '-- journal replay\n' + ''.join(line + '\n' for line in sets)
        config.write_text(text, encoding='utf-8', newline='\n')
    write_manifest(out / 'overlay')
    info = {'plan': f'{k}:{pilot}', 'players': players, 'last_tick': last, 'run': str(run), 'session': str(session),
            'dll': str(dll) if dll else None, 'sets': list(sets), 'ui': [str(p) for p in ui]}
    (out / 'replay.json').write_text(json.dumps(info, indent=1))
    return info


def play_line(out, info, ticks=None):
    out = Path(out)
    return (f'X4LAN_REPLAY_INPUTS=1 python tools/x4ls.py play --overlay "{out / "overlay"}" --snapshot "{out / "session-save.xml.gz"}" '
            f'--clients {info["players"]} --net-delay 0 --ticks {ticks or info["last_tick"]} -- '
            f'--replay-journal "{out / "journal.jsonl"}" --replay-log "{out / "recorded-relay.log"}" --replay-plan {info["plan"]}')


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest='command', required=True)
    pr = sub.add_parser('prepare')
    pr.add_argument('run', type=Path)
    pr.add_argument('session', type=Path)
    pr.add_argument('out', type=Path)
    pr.add_argument('--dll', type=Path, help='the gate to replay with (default: the kit overlay\'s own)')
    pr.add_argument('--ui', action='append', default=[], type=Path, metavar='FILE',
                    help="a Lua file put over the overlay's ui/ file of the same name (repeatable)")
    pr.add_argument('--set', dest='sets', action='append', default=[], metavar='LINE', help='a config line to append (repeatable)')
    pr.add_argument('--ticks', type=int, help='where the replay ends (default: the journal\'s last tick)')
    args = p.parse_args(argv)
    info = prepare(args.run, args.session, args.out, args.dll, args.sets, args.ui)
    print(f'plan {info["plan"]}, {info["players"]} players, journal to tick {info["last_tick"]}')
    print(play_line(args.out, info, args.ticks))
    return 0


if __name__ == '__main__':
    sys.exit(main())
