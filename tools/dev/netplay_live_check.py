"""Live checks of the Multiplayer page and its restarts, with disposable profiles only (docs/NETPLAY.md).

  python tools/dev/netplay_live_check.py restarts LOG [LOG ...] [--expect N]
      How often the player's X4 went away on the way into the game (netkit.count_restarts over the helper's helper.log
      and the lobby's launcher.log of one press); exit 1 when it is not --expect.

  python tools/dev/netplay_live_check.py public-list --kit KIT --lanes DIR [--display 3] [--seconds 300]
      A public game is drawn on another X4's page: a master server on this PC (x4ls master on 127.0.0.1, its own data
      folder), lobby A hosts a public 2-player game (x4ls host --public, lane 1), lobby B opens the Multiplayer page
      (x4ls lobby --show, lane 2). Passes when B's launcher logged the game in its BROWSE row and B's page noted it drew
      it ([X4LAN] LOBBY GAMES public=1 or more). The kit must hold a 2-player host session (a release kit with
      --prebuild-sessions, or one made before): hosting then starts no third X4.

  python tools/dev/netplay_live_check.py game --kit KIT [--joiner-kit KIT ...] --lanes DIR --request TEXT
                                             --names Ana,Tobi[,Lior] [--join-order 3,2] [--ticks T] [--display 3]
      A whole hosted game on this PC (the saved games' live proof, LAUNCHER.md "Saved games"): a master on 127.0.0.1,
      lane 1 hosts with the page's request (HOST|... or CONTINUE|...) as --names' first name (--chat-name), lanes 2..N
      join its code one after another in --join-order, each with its name, each waiting until the master gave the one
      before it its slot. Ends once the relay has stepped --ticks (or a mismatch, or a timeout) and prints the master's
      slots, the relay's verdict and the host's run folder (its saves: x4ls saved-games --runs KIT/repo/.local/runs).

  python tools/dev/netplay_live_check.py first-host --kit KIT --lanes DIR [--display 3] [--ticks 3000] [--seconds 900]
      A fresh release kit's first game (0.24: no session shipped): the first game prepared in the background
      (netprep.Preparer, run by the kit's own code: this tool's copy in KIT/repo, mode prepare), a public 2-player game
      hosted meanwhile (x4ls host, lane 1: it waits for the preparation and takes the kept session), a joiner from the
      public list (x4ls join --game-id, lane 2, the same kit: it keeps the host's save already and downloads none).
      Passes when the preparation made the session, the host waited for it, the joiner took the save without a
      download, and the relay reached --ticks with no mismatch. A local master as public-list's. Three X4s at most
      (the capture's, then the host's and the joiner's).

Two X4s run (lanes 1 and 2 of --lanes, profiles from X4LS_FIRST_PROFILE): take the two slots of C:/x4ls-locks first
(read its PROFILES.txt); first-host also runs a capture X4 (the capture profile). Every process runs below normal priority; X4's windows are kept on --display. Nothing is
started in the player's own profile, and only processes whose command line names --lanes or this run's folders are
ended."""
import argparse
import json
import os
import re
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import netkit, netprep, profile, session  # noqa: E402

BELOW_NORMAL = 0x00004000
GAMES_NOTE = re.compile(r'\[X4LAN\] LOBBY GAMES public=(\d+)')


def restarts(paths, expect=None):
    text = '\n'.join(Path(path).read_text(encoding='utf-8', errors='replace') for path in paths)
    count = netkit.count_restarts(text)
    rows = [line for line in text.splitlines() if netkit.RESTART_MARK in line or netkit.SESSION_ALONE_MARK in line]
    for row in rows:
        print('  ' + row)
    print(f'restarts: {count}')
    return 0 if expect is None or count == expect else 1


def free_port():
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


def start(command, log, env=None):
    out = open(log, 'w', encoding='utf-8', errors='replace')
    return subprocess.Popen(command, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, env=env,
                            creationflags=BELOW_NORMAL if os.name == 'nt' else 0)


def own_x4(lanes):
    """pids of the X4s started from these lanes (never another's)."""
    found = []
    for pid, _client in session.other_clients():
        command = subprocess.run(['powershell', '-NoProfile', '-Command',
                                  f"(Get-CimInstance Win32_Process -Filter \"ProcessId={pid}\").CommandLine"],
                                 capture_output=True, text=True).stdout
        if str(lanes).lower().replace('/', '\\') in command.lower():
            found.append(pid)
    return found


def public_list(args):
    kit = netkit.Kit(args.kit)
    if not any(not files.recipe.get('open') and files.players == 2 for files in netkit.host_sessions(kit).values()):
        raise SystemExit(f'{args.kit} has no 2-player host session (make_release_kit.py --prebuild-sessions 2, or host one '
                         'game first): hosting would start a third X4 for its capture')
    work = Path(tempfile.mkdtemp(prefix='netplay-live-', dir=ROOT / '.local'))
    port = free_port()
    master_url = f'http://127.0.0.1:{port}'
    python = sys.executable
    x4ls = [python, str(Path(args.kit) / 'repo' / 'tools' / 'x4ls.py')]
    env = dict(os.environ, X4LS_OWN_SETTINGS="0")   # a test X4: keeps the launcher's fixed settings, never the own profile's
    procs = []
    try:
        procs.append(start([python, str(ROOT / 'tools' / 'x4ls.py'), 'master', '--bind', '127.0.0.1', '--http-port', str(port),
                            '--echo-port', str(free_port()), '--relay-ports', '47290-47293', '--data', str(work / 'master')],
                           work / 'master.log', env))
        time.sleep(3)
        common = ['--kit', str(args.kit), '--master', master_url, '--lanes', str(args.lanes), '--close-when-over']
        procs.append(start([*x4ls, 'host', '--players', '2', '--public', '--name', 'live check', '--lane', '1',
                            '--port', str(free_port()), *common], work / 'host.log', env))
        procs.append(start([*x4ls, 'lobby', '--lane', '2', '--show', *common], work / 'page.log', env))
        end = time.time() + args.seconds
        drawn = listed = None
        page_log = profile.profile_dir(profile.PROFILES[1]) / 'x4ls-c2.log'
        while time.time() < end and (drawn is None or listed is None):
            time.sleep(3)
            if args.display:
                pids = own_x4(args.lanes)
                if pids:
                    session.tile(pids, 1280, 720, 2, args.display)
            text = (work / 'page.log').read_text(encoding='utf-8', errors='replace')
            if re.search(r"BROWSE: [1-9]\d* public game\(s\) \[[^\]]*live check", text):
                listed = True
            if page_log.is_file():
                notes = [int(n) for n in GAMES_NOTE.findall(page_log.read_text(encoding='utf-8', errors='replace'))]
                if notes and max(notes) >= 1:
                    drawn = max(notes)
        print(json.dumps({'listed_by_the_launcher': bool(listed), 'drawn_by_the_page': drawn, 'run': str(work)}))
        return 0 if listed and drawn else 1
    finally:
        for pid in own_x4(args.lanes):
            session.kill(pid)
        for proc in reversed(procs):
            if proc.poll() is None:
                session.kill(proc.pid)


CODE = re.compile(r"code = '([2-9A-Z]{4}-[2-9A-Z]{4})'")
JOINED = re.compile(r'master: game \w+: \S+ joined slot (\d)( \(its saved slot\))?')


def free_gb():
    """Free physical memory in GB (Windows), or None."""
    if os.name != 'nt':
        return None
    import ctypes

    class Status(ctypes.Structure):
        _fields_ = [('length', ctypes.c_ulong), ('load', ctypes.c_ulong), ('total', ctypes.c_ulonglong),
                    ('avail', ctypes.c_ulonglong), ('pagefile', ctypes.c_ulonglong), ('pagefile_avail', ctypes.c_ulonglong),
                    ('virtual', ctypes.c_ulonglong), ('virtual_avail', ctypes.c_ulonglong), ('extended', ctypes.c_ulonglong)]
    status = Status()
    status.length = ctypes.sizeof(Status)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return status.avail / 2 ** 30


def x4_count():
    return len(session.other_clients())


def room_for_x4(min_gb, max_x4, wait_s, log):
    """The PC's rule before every new X4: at least min_gb free and fewer than max_x4 X4s; waits up to wait_s."""
    deadline = time.time() + wait_s
    while True:
        free, count = free_gb(), x4_count()
        if (free is None or free >= min_gb) and count < max_x4:
            log.append(f'{time.strftime("%H:%M:%S")} launch: {free and round(free, 1)} GB free, {count} X4 running')
            return True
        if time.time() > deadline:
            log.append(f'{time.strftime("%H:%M:%S")} no room: {free and round(free, 1)} GB free, {count} X4 running')
            return False
        time.sleep(5)


def newest_run(runs, after):
    found = [p for p in Path(runs).glob('*-lobby*') if p.is_dir() and p.stat().st_mtime >= after]
    return max(found, key=lambda p: p.stat().st_mtime) if found else None


def game(args):
    names = [n.strip() for n in args.names.split(',') if n.strip()]
    order = [int(k) for k in args.join_order.split(',')] if args.join_order else list(range(2, len(names) + 1))
    if sorted(order) != list(range(2, len(names) + 1)):
        raise SystemExit('--join-order: every joining lane 2..N once')
    kits = [Path(args.kit)] + [Path(k) for k in (args.joiner_kit or [])]
    work = Path(tempfile.mkdtemp(prefix='netplay-game-', dir=ROOT / '.local'))
    port = free_port()
    master_url = f'http://127.0.0.1:{port}'
    python = sys.executable
    env = dict(os.environ)
    procs, started = [], time.time()
    result = {'run': str(work), 'slots': {}, 'verdict': None}

    def x4ls(lane):
        kit = kits[min(lane - 1, len(kits) - 1)]
        return [python, str(kit / 'repo' / 'tools' / 'x4ls.py')], kit

    def tile():
        if args.display:
            pids = own_x4(args.lanes)
            if pids:
                session.tile(pids, 1280, 720, len(names), args.display)

    try:
        procs.append(start([python, str(ROOT / 'tools' / 'x4ls.py'), 'master', '--bind', '127.0.0.1', '--http-port', str(port),
                            '--echo-port', str(free_port()), '--relay-ports', '47294-47297', '--data', str(work / 'master')],
                           work / 'master.log', env))
        time.sleep(3)
        command, host_kit = x4ls(1)
        mirror = work / 'host-state.lua'
        result['launches'] = []
        if not room_for_x4(args.min_free_gb, args.max_x4, args.join_wait, result['launches']):
            result['verdict'] = 'no_room'
            return 1
        common = ['--master', master_url, '--lanes', str(args.lanes), '--close-when-over']
        procs.append(start([*command, 'lobby', '--kit', str(host_kit), '--lane', '1', '--request', args.request,
                            '--chat-name', names[0], '--port', str(args.port), '--state-mirror', str(mirror),
                            '--display', str(args.display), *common], work / 'host.log', env))
        code, deadline = None, time.time() + args.join_wait
        while code is None and time.time() < deadline:
            time.sleep(3)
            tile()
            text = mirror.read_text(encoding='utf-8', errors='replace') if mirror.is_file() else ''
            found = CODE.search(text)
            code = found.group(1) if found else None
        if code is None:
            result['verdict'] = 'no_code'
            return 1
        result['code'] = code
        for lane in order:
            command, kit = x4ls(lane)
            if not room_for_x4(args.min_free_gb, args.max_x4, args.join_wait, result['launches']):
                result['verdict'] = f'no room for lane {lane}'
                return 1
            before = len(JOINED.findall((work / 'master.log').read_text(encoding='utf-8', errors='replace')))
            procs.append(start([*command, 'lobby', '--kit', str(kit), '--lane', str(lane), '--request', f'JOINCODE|{code}',
                                '--chat-name', names[lane - 1], '--display', str(args.display), *common],
                               work / f'join{lane}.log', env))
            deadline = time.time() + args.join_wait
            while time.time() < deadline:
                time.sleep(3)
                tile()
                joined = JOINED.findall((work / 'master.log').read_text(encoding='utf-8', errors='replace'))
                if len(joined) > before:
                    slot, own = joined[before]
                    result['slots'][names[lane - 1]] = {'lane': lane, 'slot': int(slot), 'saved_slot': bool(own)}
                    time.sleep(args.settle)   # its X4 done loading before the next one starts
                    break
            else:
                result['verdict'] = f'lane {lane} never joined'
                return 1
        runs = host_kit / 'repo' / '.local' / 'runs'
        deadline = time.time() + args.timeout
        while time.time() < deadline:
            time.sleep(10)
            tile()
            run = newest_run(runs, started)
            status = {}
            if run is not None and (run / 'desync-status.json').is_file():
                try:
                    status = json.loads((run / 'desync-status.json').read_text())
                except ValueError:
                    status = {}
            result.update(host_run=str(run) if run else None, tick=status.get('tick'), mismatches=status.get('mismatches'),
                          first_mismatch=status.get('first_mismatch'))
            tick = status.get('tick') or 0
            if tick > 0:   # real-time speed: ticks stepped per second of wall time over the game's own 30 Hz
                first = result.setdefault('first_seen', [tick, time.time()])
                if time.time() > first[1]:
                    result['speed'] = round((tick - first[0]) / (time.time() - first[1]) / args.tick_hz, 3)
            if status.get('first_mismatch') is not None:
                result['verdict'] = 'diverged'
                return 1
            if (status.get('tick') or 0) >= args.ticks:
                result['verdict'] = 'in_sync'
                time.sleep(20)   # the last save's files are collected
                return 0
            if all(proc.poll() is not None for proc in procs[1:]):
                result['verdict'] = 'ended'
                return 1
        result['verdict'] = 'timeout'
        return 1
    finally:
        print(json.dumps(result, indent=1))
        (work / 'result.json').write_text(json.dumps(result, indent=1))
        for pid in own_x4(args.lanes):
            session.kill(pid)
        for proc in reversed(procs):
            if proc.poll() is None:
                session.kill(proc.pid)


def prepare(args):
    """The background preparation once, as the helper runs it (netprep.Preparer: its checks, its state file), with
    this checkout's code; the capture's view in --lanes, its window on --display. Exit 0 when the session is kept."""
    kit = netkit.Kit(args.kit)

    def make(*positional, **options):
        return netkit.make_session(*positional, lanes=args.lanes, display=args.display, **options)
    preparer = netprep.Preparer(kit, print, make=make, started=0.0)
    end = time.time() + args.seconds
    while time.time() < end:
        why = preparer.step()
        if preparer.thread is not None and not preparer.thread.is_alive():
            break
        if why not in (None, 'it runs') and preparer.thread is None:
            print(f'not started: {why}')
            return 1
        time.sleep(2)
    state = netprep.read_state(kit)
    print(json.dumps(state))
    return 0 if state.get('state') == 'done' and netkit.cached_session(kit, 2, 'coop', netkit.HOST_SESSION_START) else 1


def status_files(roots, since):
    """The relays' desync-status.json written since `since` under these folders."""
    found = []
    for root in roots:
        for path in Path(root).rglob('desync-status.json'):
            try:
                if path.stat().st_mtime >= since:
                    found.append(path)
            except OSError:
                pass
    return found


def first_host(args):
    args.kit = Path(args.kit).resolve()
    kit = netkit.Kit(args.kit)
    if kit.kind != 'release' or netkit.host_sessions(kit):
        raise SystemExit(f'{args.kit} must be a fresh release kit: no kept host session')
    work = Path(tempfile.mkdtemp(prefix='netplay-first-', dir=ROOT / '.local'))
    port = free_port()
    master_url = f'http://127.0.0.1:{port}'
    python = sys.executable
    tools = Path(args.kit) / 'repo' / 'tools'
    x4ls = [python, str(tools / 'x4ls.py')]
    env = dict(os.environ)
    procs = []
    began = time.time()
    result = {'run': str(work)}
    try:
        procs.append(start([python, str(ROOT / 'tools' / 'x4ls.py'), 'master', '--bind', '127.0.0.1', '--http-port', str(port),
                            '--echo-port', str(free_port()), '--relay-ports', '47290-47293', '--data', str(work / 'master')],
                           work / 'master.log', env))
        time.sleep(3)
        preparing = start([python, str(tools / 'dev' / 'netplay_live_check.py'), 'prepare', '--kit', str(args.kit),
                           '--lanes', str(args.lanes), '--display', str(args.display), '--seconds', str(args.seconds)],
                          work / 'prepare.log', env)
        procs.append(preparing)
        end = time.time() + 120
        while not netprep.running(netprep.read_state(kit)) and time.time() < end and preparing.poll() is None:
            time.sleep(1)
        result['preparing_seen'] = netprep.running(netprep.read_state(kit))
        common = ['--kit', str(args.kit), '--master', master_url, '--lanes', str(args.lanes), '--close-when-over']
        procs.append(start([*x4ls, 'host', '--players', '2', '--public', '--name', 'first host', '--lane', '1',
                            '--port', str(free_port()), *common], work / 'host.log', env))
        end = time.time() + args.seconds
        game_id = None
        joiner = None
        ticks = None
        while time.time() < end:
            time.sleep(3)
            if args.display:
                pids = own_x4(args.lanes)
                if pids:
                    session.tile(pids, 1280, 720, 2, args.display)
            if game_id is None:
                listed = subprocess.run([*x4ls, 'games', '--kit', str(args.kit), '--master', master_url, '--json'],
                                        capture_output=True, text=True, cwd=ROOT)
                try:
                    games = [g for g in json.loads(listed.stdout or '[]') if isinstance(g, dict) and g.get('name') == 'first host']
                except ValueError:
                    games = []
                if games:
                    game_id = games[0].get('id') or games[0].get('game_id')
                    joiner = start([*x4ls, 'join', '--game-id', str(game_id), '--lane', '2', '--show', *common],
                                   work / 'join.log', env)
                    procs.append(joiner)
            statuses = status_files([Path(args.kit) / 'repo' / '.local' / 'runs', work / 'master'], began)
            for path in statuses:
                try:
                    status = json.loads(path.read_text())
                except (OSError, ValueError):
                    continue
                ticks = {'tick': status.get('tick'), 'mismatches': status.get('mismatches'),
                         'first_mismatch': status.get('first_mismatch'), 'file': str(path)}
            if ticks and (ticks['tick'] or 0) >= args.ticks:
                break
            if ticks and ticks.get('mismatches'):
                break
        logs = {name: (work / f'{name}.log').read_text(encoding='utf-8', errors='replace') if (work / f'{name}.log').is_file() else ''
                for name in ('prepare', 'host', 'join')}
        launcher = '\n'.join(path.read_text(encoding='utf-8', errors='replace')
                              for path in (Path(args.kit) / 'repo' / '.local' / 'runs').glob('*/launcher.log')
                              if path.stat().st_mtime >= began)
        result.update({
            'prepared': '"state": "done"' in logs['prepare'] and netkit.SESSION_BACKGROUND_MARK in logs['prepare'],
            'host_waited': 'waiting for the background preparation of this game' in launcher + logs['host'],
            'joiner_no_download': "session save is this PC's already" in launcher + logs['join'],
            'game_id': game_id, 'relay': ticks,
            'restart_rows': netkit.count_restarts(logs['prepare']),
        })
        ok = (result['prepared'] and result['host_waited'] and result['joiner_no_download'] and ticks is not None
              and (ticks['tick'] or 0) >= args.ticks and not ticks.get('mismatches'))
        result['pass'] = bool(ok)
        print(json.dumps(result, indent=1))
        return 0 if ok else 1
    finally:
        for pid in own_x4(args.lanes):
            session.kill(pid)
        for proc in reversed(procs):
            if proc.poll() is None:
                session.kill(proc.pid)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    r = sub.add_parser('restarts')
    r.add_argument('logs', nargs='+', type=Path)
    r.add_argument('--expect', type=int)
    p = sub.add_parser('public-list')
    p.add_argument('--kit', type=Path, required=True)
    p.add_argument('--lanes', type=Path, required=True)
    p.add_argument('--display', type=int, default=3)
    p.add_argument('--seconds', type=int, default=300)
    g = sub.add_parser('game')
    g.add_argument('--kit', type=Path, required=True)
    g.add_argument('--joiner-kit', type=Path, action='append', help='lane 2.. kits in order (default: --kit)')
    g.add_argument('--lanes', type=Path, required=True)
    g.add_argument('--request', required=True, help='the host page\'s request: HOST|... or CONTINUE|...')
    g.add_argument('--names', required=True, help='every lane\'s chat name, lane 1 (the host) first')
    g.add_argument('--join-order', default='', help='the joining lanes in order (default 2..N)')
    g.add_argument('--ticks', type=int, default=27000, help='the relay\'s step to reach (30 Hz: 27,000 = 15 minutes)')
    g.add_argument('--display', type=int, default=3)
    g.add_argument('--port', type=int, default=47310, help="the host's relay (UDP) and lobby (TCP, port + 1)")
    g.add_argument('--tick-hz', type=int, default=30)
    g.add_argument('--min-free-gb', type=float, default=12, help='free memory needed before each new X4 (the PC rule)')
    g.add_argument('--settle', type=int, default=45, help='seconds after a join before the next X4 starts')
    g.add_argument('--max-x4', type=int, default=4, help='X4s on this PC at most, every owner\'s')
    g.add_argument('--join-wait', type=int, default=900, help='seconds for the code and for each join')
    g.add_argument('--timeout', type=int, default=3600)
    for name in ('first-host', 'prepare'):
        f = sub.add_parser(name)
        f.add_argument('--kit', type=Path, required=True)
        f.add_argument('--lanes', type=Path, required=True)
        f.add_argument('--display', type=int, default=3)
        f.add_argument('--seconds', type=int, default=900)
        f.add_argument('--ticks', type=int, default=3000)
    args = parser.parse_args(argv)
    if args.command == 'restarts':
        return restarts(args.logs, args.expect)
    if args.command == 'game':
        return game(args)
    if args.command == 'prepare':
        return prepare(args)
    if args.command == 'first-host':
        return first_host(args)
    return public_list(args)


if __name__ == '__main__':
    sys.exit(main())
