"""The players' problem reports on the master, over ssh (docs/NETPLAY.md, "Problem reports").

    py -3.12 tools/dev/fetch_reports.py --ssh root@MASTER list [--date 2026-12-01] [--release R] [--desyncs] [--auto|--manual]
    py -3.12 tools/dev/fetch_reports.py --ssh root@MASTER get R-7KQ2 [R-...]
    py -3.12 tools/dev/fetch_reports.py --ssh root@MASTER game 0123456789abcdef
    py -3.12 tools/dev/fetch_reports.py show .local/reports/R-7KQ2

The master keeps every report under <data>/reports/<date>/<code>/ (report.zip, meta.json, relay/ when it relayed the
game) and one row per report in <data>/reports/index.jsonl; a relay-mode game's own relay files are kept there as
G-<game id> after the game, whether or not anybody sent a report. There is no HTTP listing: this tool reads the index
and the folders with ssh (--ssh, or the environment variable X4MP_REPORTS_SSH; nothing of it is stored here).

get and game download into .local/reports/<code>/ (report.zip unpacked into files/, the relay files into relay/) and
print a one-screen summary of each: the release, the game and slot, why it was sent, the note, the players, the first
desync tick and the digest parts that differ there, the stop reasons, and the first lines of errors.log."""
import argparse
import io
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
def default_data():
    """The master's data folder on its server: $X4MP_MASTER_DATA, else the one line of ~/.x4mp/master_data.txt, else
    a generic path (deployments differ; the repository names no server account)."""
    env = os.environ.get('X4MP_MASTER_DATA')
    if env:
        return env
    note = Path.home() / '.x4mp' / 'master_data.txt'
    try:
        return note.read_text(encoding='utf-8').strip() or '/srv/x4mp-master/data'
    except OSError:
        return '/srv/x4mp-master/data'


DATA = default_data()
CODE = re.compile(r'(?:R-[A-HJ-NP-Z2-9]{4}|G-[0-9a-f]{16})')
GAME = re.compile(r'[A-Za-z0-9_-]{1,64}')
DATE = re.compile(r'\d{4}-\d{2}-\d{2}')
STOP_ROW = re.compile(r'(SESSION_ENDED [^\n]*|NATIVE_GATE STOP[^\n]*|stopped[^\n]{0,120})')


def ssh_run(target, command, run=subprocess.run):
    done = run(['ssh', '-o', 'BatchMode=yes', target, command], capture_output=True)
    if done.returncode:
        raise SystemExit(f'ssh {command.split()[0]}: {done.stderr.decode(errors="replace").strip()[:300]}')
    return done.stdout


def index_rows(target, data=DATA, run=subprocess.run):
    text = ssh_run(target, f'cat {data}/reports/index.jsonl 2>/dev/null || true', run).decode('utf-8', 'replace')
    rows = []
    for line in text.splitlines():
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if isinstance(row, dict) and CODE.fullmatch(str(row.get('code') or '')):
            rows.append(row)
    return rows


def matching(rows, date='', release='', desyncs=False, auto=None, game=''):
    out = []
    for row in rows:
        if date and row.get('date') != date:
            continue
        if release and row.get('release') != release:
            continue
        if game and row.get('game') != game:
            continue
        if desyncs and not (row.get('kind') == 'desync' or row.get('desync')):
            continue
        if auto is not None and bool(row.get('auto')) != auto:
            continue
        out.append(row)
    return out


def row_line(row):
    note = f'  "{row["note"][:50]}"' if row.get('note') else ''
    extra = ''
    if row.get('kind') == 'relay':
        extra = f'  step {row.get("step")}, desync {row.get("desync")}, first {row.get("first_mismatch")}'
    return (f'{row.get("date", "?")}  {row["code"]:<19} {row.get("kind", "?"):<8} {"auto" if row.get("auto") else "hand":<4} '
            f'game {row.get("game") or "-":<16} slot {row.get("slot", 0)}  {row.get("release", "?")}  '
            f'{int(row.get("size") or 0) >> 10} KiB{extra}{note}')


def download(target, row, out_root, data=DATA, run=subprocess.run):
    """The report's folder from the master (a tar over ssh), unpacked safely into out_root/<code>/."""
    code, date = row['code'], row.get('date', '')
    if not CODE.fullmatch(code) or not DATE.fullmatch(date):
        raise SystemExit(f'not a report row: {row}')
    raw = ssh_run(target, f'tar -C {data}/reports/{date} -cf - {code}', run)
    out = Path(out_root)
    out.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(raw)) as tar:
        for member in tar.getmembers():
            parts = Path(member.name).parts
            if not member.isfile() or member.name.startswith('/') or '..' in parts or parts[0] != code:
                continue
            dest = out.joinpath(*parts)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(tar.extractfile(member).read())
    folder = out / code
    unpack(folder)
    return folder


def unpack(folder):
    """report.zip into files/ (names checked: nothing outside the folder)."""
    archive = Path(folder) / 'report.zip'
    if not archive.is_file():
        return
    dest = Path(folder) / 'files'
    with zipfile.ZipFile(archive) as z:
        for info in z.infolist():
            parts = Path(info.filename).parts
            if info.is_dir() or info.filename.startswith(('/', '\\')) or '..' in parts or ':' in info.filename:
                continue
            target = dest.joinpath(*parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(z.read(info))


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding='utf-8', errors='replace'))
    except (OSError, ValueError):
        return None


def digest_parts(barrier):
    """The parts of the digest rows that differ at the first mismatch: (tick, ['part: slot1=.. slot2=..', ...])."""
    if not isinstance(barrier, dict):
        return None, []
    first = barrier.get('first_digest_mismatch')
    states = barrier.get('states') if isinstance(barrier.get('states'), dict) else {}
    rows = states.get(str(first)) if first is not None else None
    if not isinstance(rows, dict):
        return first, []
    slots = {str(slot): row for slot, row in rows.items() if isinstance(row, dict)}
    keys = sorted({key for row in slots.values() for key in row})
    differ = []
    for key in keys:
        values = {slot: row.get(key) for slot, row in slots.items()}
        if key in ('blob', 'real', 'arrived') or len({json.dumps(value, sort_keys=True) for value in values.values()}) < 2:
            continue
        shown = ' '.join(f'{slot}={str(value)[:24]}' for slot, value in sorted(values.items()))
        differ.append(f'{key}: {shown}')
    return first, differ[:8]


def summary(folder, out=print):
    """One screen about a fetched report folder."""
    folder = Path(folder)
    meta = read_json(folder / 'meta.json') or {}
    files = folder / 'files'
    inside = read_json(files / 'report.json') or {}
    out(f'== {meta.get("code", folder.name)}  {meta.get("kind", inside.get("kind", "?"))}'
        f'{" (auto)" if meta.get("auto") else ""}  {meta.get("date", "")}')
    out(f'release {meta.get("release") or inside.get("release")}  game {meta.get("game") or inside.get("game") or "-"}  '
        f'slot {meta.get("slot", inside.get("slot"))}')
    if meta.get('note') or inside.get('note'):
        out(f'note: {meta.get("note") or inside.get("note")}')
    if inside.get('scrubbed'):
        out('taken out: ' + ', '.join(f'{key} {value}' for key, value in sorted(inside['scrubbed'].items())))
    summaries = sorted(files.glob('runs/*/summary.json')) if files.is_dir() else []
    for path in summaries:
        data = read_json(path) or {}
        out(f'run {path.parent.name}: {data.get("outcome")}, slot {data.get("slot")}, mode {data.get("mode")}, '
            f'tick {data.get("tick")}, ended: {str(data.get("ended") or "")[:80]}')
        if data.get('stopped') or data.get('session_ended'):
            out(f'  stops: {data.get("stopped") or {}}  session ended: {data.get("session_ended") or {}}')
        if data.get('first_desync') is not None:
            out(f'  first desync {data.get("first_desync")}, desync ticks {data.get("desync_ticks")}')
    for name in ('relay/desync-status.json', 'desync-status.json', *(str(p.relative_to(folder)) for p in sorted(files.glob('runs/*/desync-status.json')))):
        status = read_json(folder / name)
        if isinstance(status, dict):
            out(f'{name}: tick {status.get("tick")}, desync {status.get("desync")}, first {status.get("first_mismatch")}, '
                f'mismatches {status.get("mismatches")}, slots {status.get("slots")}')
    for path in [folder / 'relay/native-barrier.json', folder / 'native-barrier.json', *sorted(files.glob('runs/*/native-barrier.json'))]:
        first, differ = digest_parts(read_json(path))
        if first is not None:
            out(f'{path.relative_to(folder)}: first digest mismatch {first}' + (': ' if differ else ''))
            for line in differ:
                out(f'  {line}')
    stops = []
    for path in sorted(files.glob('**/*.log')) if files.is_dir() else []:
        if path.name in ('launcher.log', 'engine-output.log'):
            text = path.read_text(encoding='utf-8', errors='replace')
            stops += [f'{path.parent.name}/{path.name}: {m[:140]}' for m in STOP_ROW.findall(text) if 'SESSION_ENDED' in m
                      or 'NATIVE_GATE STOP' in m][:3]
    for line in stops[:6]:
        out(f'stop: {line}')
    for path in sorted(files.glob('runs/*/errors.log')) if files.is_dir() else []:
        lines = [line for line in path.read_text(encoding='utf-8', errors='replace').splitlines() if line.strip()]
        if lines:
            out(f'{path.relative_to(files)} ({len(lines)} lines):')
            for line in lines[:8]:
                out(f'  {line[:150]}')
    for path in sorted(files.glob('**/x4lan-crash.txt')) if files.is_dir() else []:
        out(f'crash: {path.read_text(encoding="utf-8", errors="replace").strip()[:200]}')
    if inside.get('left_out'):
        out(f'left out: {", ".join(entry["name"] for entry in inside["left_out"][:6])}')


def main(argv=None, run=subprocess.run, out=print):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--ssh', default=os.environ.get('X4MP_REPORTS_SSH', ''), help='USER@MASTER (or X4MP_REPORTS_SSH)')
    parser.add_argument('--data', default=DATA, help=f'the master\'s data folder (default {DATA})')
    parser.add_argument('--out', default=str(ROOT / '.local/reports'), help='where reports are unpacked')
    sub = parser.add_subparsers(dest='command', required=True)
    listing = sub.add_parser('list', help='the index, newest last')
    listing.add_argument('--date', default='')
    listing.add_argument('--release', default='')
    listing.add_argument('--game', default='')
    listing.add_argument('--desyncs', action='store_true', help='desync reports and relay files of desynced games only')
    kind = listing.add_mutually_exclusive_group()
    kind.add_argument('--auto', action='store_true', help='automatic reports only')
    kind.add_argument('--manual', action='store_true', help='reports sent by hand only')
    listing.add_argument('--last', type=int, default=50)
    getting = sub.add_parser('get', help='fetch reports by code')
    getting.add_argument('codes', nargs='+')
    game = sub.add_parser('game', help='fetch every report of a game id (and the relay files of that game)')
    game.add_argument('game_id')
    show = sub.add_parser('show', help='the summary of a fetched report folder')
    show.add_argument('folder')
    args = parser.parse_args(argv)
    if args.command == 'show':
        summary(args.folder, out)
        return 0
    if not args.ssh:
        parser.error('--ssh USER@MASTER (or the environment variable X4MP_REPORTS_SSH)')
    rows = index_rows(args.ssh, args.data, run)
    if args.command == 'list':
        auto = True if args.auto else False if args.manual else None
        found = matching(rows, args.date, args.release, args.desyncs, auto, args.game)
        for row in found[-args.last:]:
            out(row_line(row))
        out(f'{len(found)} of {len(rows)} rows')
        return 0
    if args.command == 'get':
        wanted = [code.upper() if code.upper().startswith('R-') else code for code in args.codes]
        found = [row for row in rows if row['code'] in wanted]
        missing = sorted(set(wanted) - {row['code'] for row in found})
        if missing:
            out(f'not in the index: {", ".join(missing)}')
    else:
        if not GAME.fullmatch(args.game_id):
            parser.error('a game id')
        found = matching(rows, game=args.game_id)
        out(f'game {args.game_id}: {len(found)} report(s) and relay files: '
            + ', '.join(f'{row["code"]} (slot {row.get("slot")}, {row.get("kind")})' for row in found))
    for row in found:
        folder = download(args.ssh, row, args.out, args.data, run)
        out('')
        summary(folder, out)
    return 0 if found else 1


if __name__ == '__main__':
    sys.exit(main())
