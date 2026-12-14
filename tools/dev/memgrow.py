"""Memory growth of test X4 clients: one modded client (--solo), a pair at the relay's 150 ms, or plain X4, in the same
scene, with every X4's memory sampled from outside and the gate's MEMORY rows (diagnostics/mem_count.h) from inside.

    python tools/dev/memgrow.py overlay --name NAME --dll DLL --session-dir DIR [--plan map|still|battle] [--minutes 6]
                                        [--save-every 0] [--set native_gate_KEY=V ...]
    python tools/dev/memgrow.py solo --name NAME [--slot 1]           one X4 on lock x4-d (profile index 2)
    python tools/dev/memgrow.py pair --name NAME                      two X4 on x4-a + x4-b (profile index 4), 150 ms
    python tools/dev/memgrow.py report SAMPLES.jsonl [...]            growth per minute and per hour, top regions
    python tools/dev/memgrow.py rows LOG [...]                        the MEMORY rows of client logs

What the sampler records every --every seconds (read only: psutil, VirtualQueryEx, never anything written into X4):
each X4 whose executable lies under the run's lanes folder: private bytes, working set, and its address space summed by
kind (private committed, mapped, image) and by allocation size: committed bytes of allocations under 1 MB, 1-64 MB,
64 MB-1 GB and over, and the 12 biggest private allocations (base, committed). Every --map-every seconds a full list of
committed private allocations (base -> bytes) goes beside the samples; `report` diffs the first and last full lists:
which allocations grew and which appeared (X4's heap segments, the gate's tables, the Lua heap, the GPU driver's).

Plans (player 1's UI replay list; slot 2 idles or is stood in):
  map     tick 150 the whole map known (md x4lan_memgrow_known.xml), 300 X4's autopilot to the Argon wharf AVK-777, 600 the map
          opened, 620/650 its camera 3,000 km out over player 1's ship (the showcase take map4: 6 GB in 2.4 game minutes)
  mapnear the same with the map 60 km out
  still   nothing: the ship at rest where the save has it
Watchdog: the run stops when C:/x4ls-locks/USER-PLAYING.txt appears, when the PC has under 5 GB free, or when an X4 of
the run passes --max-private GB."""
import argparse
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from ctypes import wintypes
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT / 'src'), str(HERE)]
OUT = ROOT / '.local/memgrow'
LOCKS = Path('C:/x4ls-locks')
NAME = 'X4-Multiplayer-memgrow'
WHARF = '000000000001b820'      # AVK-777, Argon Prime (the 0.23.0 discover session save)
FAR2 = '000000000001505c'       # an Argon trade station in cluster_29 (the same save): slot 2's far target
STOP = 0x7b
MD_KNOWN = OUT / 'md/x4lan_memgrow_known.xml'
PINNED = 'C:/x4-900-pinned'     # the pinned 9.00 installation for test views (Steam updated X4 on 2 Dec 11:50; never written into)


def plan(kind):
    if kind in ('map2', 'map2near'):          # a pair: both players' maps open, far out (the take map4 had all four)
        one, two = plan('map' if kind == 'map2' else 'mapnear')[0], []
        two += [row for row in one if row[1] != 'ui_raw']
        return [one, two]
    one = []
    if kind == 'mapstill':                   # the whole map known and the map far out, the ship at rest (no autopilot)
        return [[[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1], [250, 'input', 'action', STOP, 0], [600, 'menu_open', 'MapMenu'],
                 [620, 'map_zoom', 3000000], [650, 'map_zoom', 3000000]], []]
    if kind in ('fly2', 'map2fly'):          # a pair: both fly by X4's autopilot to far stations (another one each)
        far = [[600, 'menu_open', 'MapMenu'], [620, 'map_zoom', 3000000], [650, 'map_zoom', 3000000]] if kind == 'map2fly' else []
        return [[[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1], [250, 'input', 'action', STOP, 0], [300, 'ap_obj', WHARF]] + far,
                [[250, 'input', 'action', STOP, 0], [300, 'ap_obj', FAR2]] + far]
    if kind == 'flyfollow':                  # 'fly', and slot 2's ship put 400 m beside slot 1's every 150 ticks (canonical, MD
        # SlotNear): one view point area instead of two (the stood-in slot 2's ship otherwise stays at the start)
        follow = [[t, 'slot_near', 2, 1, 400] for t in range(330, 5401, 150)]
        return [[[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1], [250, 'input', 'action', STOP, 0], [300, 'ap_obj', WHARF]] + follow, []]
    if kind == 'far':                        # the whole map known, X4's autopilot to a station many sectors away, no map
        return [[[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1], [250, 'input', 'action', STOP, 0], [300, 'ap_obj', FAR2]], []]
    if kind == 'fly':                        # the whole map known, X4's autopilot to the wharf, no map
        return [[[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1], [250, 'input', 'action', STOP, 0], [300, 'ap_obj', WHARF]], []]
    if kind in ('map', 'mapnear', 'known'):
        one += [[150, 'ui_raw', 'X4LAN_UiReplay', 'MemgrowKnown', 1]]
    if kind in ('map', 'mapnear', 'mapunknown', 'known'):
        one += [[250, 'input', 'action', STOP, 0], [300, 'ap_obj', WHARF]]
    if kind in ('map', 'mapnear', 'mapunknown'):
        far = 60000 if kind == 'mapnear' else 3000000
        one += [[600, 'menu_open', 'MapMenu'], [620, 'map_zoom', far], [650, 'map_zoom', far]]
    return [one, []]


def lua(value):
    if isinstance(value, (list, tuple)):
        return '{' + ','.join(lua(v) for v in value) + '}'
    if isinstance(value, str):
        return "'" + value.replace('\\', '\\\\').replace("'", "\\'") + "'"
    if value is None:
        return 'nil'
    if value is True or value is False:
        return 'true' if value else 'false'
    return repr(value)


def manifest(overlay):
    import hashlib
    sums = {str(f.relative_to(overlay)).replace('\\', '/'): hashlib.sha256(f.read_bytes()).hexdigest()
            for f in sorted(overlay.rglob('*')) if f.is_file() and f.name != 'x4lane-manifest.json'}
    (overlay / 'x4lane-manifest.json').write_text(json.dumps(sums, indent=2) + '\n')


def make_overlay(args):
    sess, out = Path(args.session_dir), OUT / 'sessions' / args.name
    out.mkdir(parents=True, exist_ok=False)
    shutil.copyfile(sess / 'session-save.xml.gz', out / 'session-save.xml.gz')
    sets = ['native_gate_ui_replay_script=' + lua(plan(args.plan)), 'native_gate_memory_rows=%d' % args.memory_rows] + list(args.set)
    cmd = [sys.executable, str(ROOT / 'tools/build_play_overlay.py'), '--snapshot', str(out / 'session-save.xml.gz'), '--gate-dll',
           str(Path(args.dll).resolve()), '--out', str(out / 'overlay'), '--players', '2', '--mode', 'coop', '--minutes',
           str(args.minutes), '--lua-block', 'Pause,Unpause,SaveGame,LoadGame', '--join-mode', 'report',
           '--save-every', str(args.save_every), '--session', str(sess / 'session.json')]
    for item in sets:
        cmd += ['--set', item]
    with open(str(out) + '.log', 'w', encoding='utf-8') as f:
        f.write('$ ' + ' '.join(cmd) + '\n')
        f.flush()
        code = subprocess.call(cmd, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT)
    if code:
        raise SystemExit('build_play_overlay failed (%d): %s.log' % (code, out))
    if args.plan in ('map', 'mapnear', 'known', 'map2', 'map2near', 'mapstill', 'fly', 'fly2', 'map2fly', 'far', 'flyfollow'):
        shutil.copyfile(MD_KNOWN, out / 'overlay/md' / MD_KNOWN.name)
        manifest(out / 'overlay')
    print('overlay %s' % (out / 'overlay'))


# ---------------------------------------------------------------------------------------------------------------------
# Address space (read only)

class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_uint64), ('AllocationBase', ctypes.c_uint64), ('AllocationProtect', wintypes.DWORD),
                ('PartitionId', wintypes.WORD), ('pad', wintypes.WORD), ('RegionSize', ctypes.c_uint64), ('State', wintypes.DWORD),
                ('Protect', wintypes.DWORD), ('Type', wintypes.DWORD), ('pad2', wintypes.DWORD)]


MEM_COMMIT, MEM_PRIVATE, MEM_MAPPED, MEM_IMAGE = 0x1000, 0x20000, 0x40000, 0x1000000
if os.name == 'nt':
    K = ctypes.WinDLL('kernel32', use_last_error=True)
    K.OpenProcess.restype = wintypes.HANDLE
    K.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    K.VirtualQueryEx.restype = ctypes.c_size_t
    K.VirtualQueryEx.argtypes = [wintypes.HANDLE, ctypes.c_uint64, ctypes.POINTER(MBI), ctypes.c_size_t]
    K.CloseHandle.argtypes = [wintypes.HANDLE]


def address_space(pid):
    """{base: [committed, type]} of every allocation with committed pages, and the region count."""
    h = K.OpenProcess(0x0400 | 0x0010, False, pid)        # QUERY_INFORMATION | VM_READ
    if not h:
        return None, 0
    allocs, at, regions, m = {}, 0, 0, MBI()
    try:
        while at < 0x7fffffff0000 and K.VirtualQueryEx(h, at, ctypes.byref(m), ctypes.sizeof(m)):
            regions += 1
            if m.State == MEM_COMMIT:
                a = allocs.setdefault(m.AllocationBase, [0, m.Type])
                a[0] += m.RegionSize
            nxt = m.BaseAddress + m.RegionSize
            if nxt <= at:
                break
            at = nxt
    finally:
        K.CloseHandle(h)
    return allocs, regions


def summary(allocs):
    out = {'private': 0, 'mapped': 0, 'image': 0, 'p_lt1m': 0, 'p_1m_64m': 0, 'p_64m_1g': 0, 'p_ge1g': 0, 'p_count': 0}
    big = []
    for base, (size, kind) in allocs.items():
        if kind == MEM_PRIVATE:
            out['private'] += size
            out['p_count'] += 1
            key = 'p_lt1m' if size < 2 ** 20 else 'p_1m_64m' if size < 2 ** 26 else 'p_64m_1g' if size < 2 ** 30 else 'p_ge1g'
            out[key] += size
            big.append((size, base))
        elif kind == MEM_MAPPED:
            out['mapped'] += size
        else:
            out['image'] += size
    out['top'] = [['%x' % b, s] for s, b in sorted(big, reverse=True)[:12]]
    return out


VTABLES = OUT / 'vtables.json'      # {hex RVA of a class's primary vtable: class}, from X4.exe's RTTI (objects --build)


def vtable_map(exe=None):
    if not VTABLES.exists():
        import linux_pair_rtti
        found = linux_pair_rtti.windows_vtables(exe or r'C:\Program Files (x86)\Steam\steamapps\common\X4 Foundations\X4.exe')
        VTABLES.write_text(json.dumps({hex(row['win_vtable']): cls for cls, rows in found.items() for row in rows if row['offset'] == 0}))
    return {int(k, 16): v for k, v in json.loads(VTABLES.read_text()).items()}


def image_base(pid):
    import psutil
    for m in psutil.Process(pid).memory_maps(grouped=False):
        if m.path.lower().endswith('\\x4.exe'):
            return int(m.addr.split('-')[0], 16)
    raise OSError('no X4.exe image in %d' % pid)


def objects(pid, vtables, bases=None):
    """{class: count} of the qwords in the process's committed private memory that are a class's primary vtable (the
    first word of a live, or a freed and not yet reused, object of that class); bases: only those allocations."""
    import numpy as np
    base = image_base(pid)
    keys = np.array(sorted(vtables), dtype=np.uint64) + np.uint64(base)
    lo, hi = int(keys[0]), int(keys[-1]) + 1
    h = K.OpenProcess(0x0400 | 0x0010, False, pid)
    if not h:
        raise OSError('cannot open %d' % pid)
    K.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    counts, scanned, zero_pages, paths = {}, 0, 0, {}
    buf = ctypes.create_string_buffer(1 << 24)
    got = ctypes.c_size_t()
    m, at = MBI(), 0
    try:
        while at < 0x7fffffff0000 and K.VirtualQueryEx(h, at, ctypes.byref(m), ctypes.sizeof(m)):
            readable = m.Protect & 0xee and not m.Protect & 0x100      # any read access, no guard page
            if m.State == MEM_COMMIT and m.Type == MEM_PRIVATE and readable and (bases is None or m.AllocationBase in bases):
                pos, end = m.BaseAddress, m.BaseAddress + m.RegionSize
                while pos < end:
                    n = min(len(buf), end - pos)
                    if K.ReadProcessMemory(h, pos, buf, n, ctypes.byref(got)) and got.value:
                        raw = buf.raw[:got.value - got.value % 8]
                        words = np.frombuffer(raw, dtype=np.uint64)
                        if words.size >= 512 and words.size % 512 == 0:
                            zero_pages += int((~words.reshape(-1, 512).any(axis=1)).sum())
                        for hit in ASSET_PATH.findall(raw):
                            key = b'/'.join(re.split(rb'[\\/]', hit.lower())[:3]).decode('latin-1')
                            paths[key] = paths.get(key, 0) + 1
                        cand = words[(words >= lo) & (words < hi)]
                        if cand.size:
                            cand = cand[np.isin(cand, keys)]
                            vals, cnt = np.unique(cand, return_counts=True)
                            for v, c in zip(vals.tolist(), cnt.tolist()):
                                counts[v - base] = counts.get(v - base, 0) + c
                        scanned += got.value
                    pos += n
            nxt = m.BaseAddress + m.RegionSize
            if nxt <= at:
                break
            at = nxt
    finally:
        K.CloseHandle(h)
    out = {vtables[k]: c for k, c in counts.items()}
    out['#zero_pages'] = zero_pages
    for key, n in paths.items():
        out['#path ' + key] = n
    return out, scanned


ASSET_PATH = re.compile(rb'(?i)(?:assets|extensions|libraries|shadergl|textures)[\\/][a-z0-9_\\/.-]{3,160}')


class Sampler(threading.Thread):
    def __init__(self, folder, out, every=10.0, map_every=120.0, objects_at=()):
        super().__init__(daemon=True)
        self.folder = str(folder).lower().replace('/', '\\')
        self.out, self.every, self.map_every = Path(out), every, map_every
        self.stop_flag = threading.Event()
        self.last_map = {}
        self.latest = {}
        self.objects_at = sorted(objects_at)    # seconds after a client passed 6 GB private: an object census then
        self.loaded = {}
        self.objects_done = {}

    def census(self, pid, t):
        try:
            t0 = time.time()
            counts, scanned = objects(pid, vtable_map())
            with open(self.out.with_name(self.out.stem + '-objects.jsonl'), 'a', encoding='utf-8') as f:
                f.write(json.dumps({'pid': pid, 't': round(t, 2), 'after_load_s': round(t - self.loaded[pid], 1), 'scanned': scanned,
                                    'took_s': round(time.time() - t0, 1), 'counts': counts}) + '\n')
        except Exception as error:     # noqa: BLE001  (a census is a side measurement)
            print('object census of %d failed: %s' % (pid, error), flush=True)

    def pids(self):
        import psutil
        found = {}
        for p in psutil.process_iter(['pid', 'name', 'exe']):
            if (p.info.get('name') or '').lower() == 'x4.exe' and lanes_process(p.info, self.folder, x4_only=True):
                found[p.pid] = p
        return found

    def run(self):
        import psutil
        maps = self.out.with_name(self.out.stem + '-maps.jsonl')
        with open(self.out, 'a', encoding='utf-8') as f, open(maps, 'a', encoding='utf-8') as fm:
            while not self.stop_flag.is_set():
                t = time.time()
                for pid, p in self.pids().items():
                    try:
                        mem = p.memory_info()
                        allocs, regions = address_space(pid)
                        row = {'pid': pid, 't': round(t, 2), 'exe': p.info.get('exe'), 'private': getattr(mem, 'private', 0), 'ws': mem.rss,
                               'regions': regions, 'free_gb': round(psutil.virtual_memory().available / 2 ** 30, 2)}
                        if allocs is not None:
                            row.update(summary(allocs))
                            if t - self.last_map.get(pid, 0) >= self.map_every:
                                self.last_map[pid] = t
                                fm.write(json.dumps({'pid': pid, 't': round(t, 2), 'allocs': {'%x' % b: [s, k] for b, (s, k) in allocs.items()}}) + '\n')
                                fm.flush()
                        self.latest[pid] = row
                        f.write(json.dumps(row) + '\n')
                        if row['private'] > 6 * 2 ** 30:
                            self.loaded.setdefault(pid, t)
                        done = self.objects_done.setdefault(pid, 0)
                        if pid in self.loaded and done < len(self.objects_at) and t - self.loaded[pid] >= self.objects_at[done]:
                            self.objects_done[pid] = done + 1
                            # beside the sampling (a census reads all of X4's memory, about a minute): the samples go on
                            threading.Thread(target=self.census, args=(pid, t), daemon=True).start()
                    except (psutil.Error, OSError):
                        pass
                f.flush()
                self.stop_flag.wait(max(0.5, self.every - (time.time() - t)))

    def stop(self):
        self.stop_flag.set()
        self.join(60)


# ---------------------------------------------------------------------------------------------------------------------
# Runs

def free_gb():
    import psutil
    return psutil.virtual_memory().available / 2 ** 30


def say(text):
    line = time.strftime('%H:%M:%S ') + text
    print(line, flush=True)
    with open(OUT / 'runs.log', 'a', encoding='utf-8') as f:
        f.write(line + '\n')


def take_locks(slots, what):
    for s in slots:
        (LOCKS / s).mkdir()          # atomic: FileExistsError = taken
        (LOCKS / s / 'owner.txt').write_text('%s (%s; lanes C:/x4ls-lanes-memgrow) %s\n' % (NAME, what, time.strftime('%Y-%m-%d %H:%M:%S')),
                                             encoding='utf-8')


def release_locks(slots):
    for s in slots:
        try:
            owner = (LOCKS / s / 'owner.txt').read_text(encoding='utf-8')
        except OSError:
            continue
        if owner.startswith(NAME):
            shutil.rmtree(LOCKS / s, ignore_errors=True)


def lanes_process(info, lanes, x4_only=False):
    """A process of this run: its image under the lanes folder (x4_only=False: or a Python whose command line names that
    folder, its launcher), the folder a whole path component (laptop_run.names_folder). 5 Dec: the bare prefix
    'exe.startswith(lanes)' made a kill aimed at C:/x4ls-lanes stop every run on C:/x4ls-lanes-<anything> as well."""
    from laptop_run import names_folder
    if names_folder(info.get('exe') or '', lanes):
        return True
    cmd = ' '.join(info.get('cmdline') or [])
    return not x4_only and 'python' in (info.get('name') or '').lower() and names_folder(cmd, lanes)


def kill_lanes(lanes, x4_only=False):
    """This run's X4 (x4_only=False: and its launcher), by its lanes path only (lanes_process)."""
    import psutil
    for p in psutil.process_iter(['pid', 'name', 'exe', 'cmdline']):
        if lanes_process(p.info, lanes, x4_only):
            try:
                p.kill()
            except psutil.Error:
                pass


def run_play(args, slots, first_profile, solo=None, clients=None, net_delay=None):
    lanes = Path(args.lanes)
    sess = OUT / 'sessions' / args.session
    if not (sess / 'overlay').exists():
        raise SystemExit('no overlay %s' % sess)
    if (LOCKS / 'USER-PLAYING.txt').exists():
        raise SystemExit('USER-PLAYING.txt exists: nothing starts')
    need = len([solo] if solo else range(clients))
    if free_gb() < 12:
        raise SystemExit('%.1f GB free: under 12 GB' % free_gb())
    if (ROOT / '.local/x4ls/session.json').exists():    # one x4ls session per checkout: another of this tree runs (or crashed)
        raise SystemExit('a session of this checkout is recorded (another run of this tree, or x4ls clean after a crash)')
    take_locks(slots, args.what or ('memory growth, %s' % args.name))
    samples = OUT / ('%s-samples.jsonl' % args.name)
    samples.unlink(missing_ok=True)
    samples.with_name(samples.stem + '-maps.jsonl').unlink(missing_ok=True)
    samples.with_name(samples.stem + '-objects.jsonl').unlink(missing_ok=True)
    sampler = Sampler(lanes, samples, args.every, args.map_every, objects_at(args))
    sampler.start()
    runs = ROOT / '.local/runs'
    before = set(runs.glob('2*')) if runs.exists() else set()
    cmd = [sys.executable, str(ROOT / 'tools/x4ls.py'), 'play', '--overlay', str(sess / 'overlay'), '--snapshot',
           str(sess / 'session-save.xml.gz'), '--close-when-over', '--never-focus', '--size', args.size, '--display', '3',
           '--lanes', str(lanes)]
    cmd += ['--solo', str(solo)] if solo else ['--clients', str(clients)]
    if args.game:
        cmd += ['--game', str(args.game)]
    if net_delay is not None:
        cmd += ['--net-delay', str(net_delay)]
    if args.keep_saves:
        cmd += ['--keep-saves', str(args.keep_saves)]
    env = dict(os.environ, X4LS_FIRST_PROFILE=str(first_profile), X4LS_BESIDE='1', X4LS_LAUNCH_MIN_FREE_GB='12')
    host_log = OUT / ('%s-host.log' % args.name)
    why, started, lowered = None, time.time(), set()
    say('%s: %s, slots %s, %.1f GB free' % (args.name, 'solo %d' % solo if solo else '%d clients' % clients, ','.join(slots), free_gb()))
    try:
        with open(host_log, 'w', encoding='utf-8') as out:
            out.write('$ ' + ' '.join(cmd) + '\n')
            out.flush()
            host = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT)
            import release_check
            while host.poll() is None:
                time.sleep(2)
                pids = {int(p) for p in re.findall(r'client \d+: pid (\d+)', host_log.read_text(encoding='utf-8', errors='replace'))} - lowered
                if pids:
                    release_check.below_normal(pids)
                    lowered |= pids
                if (LOCKS / 'USER-PLAYING.txt').exists():
                    why = 'USER-PLAYING.txt appeared'
                elif lowered and free_gb() < 5:
                    why = 'under 5 GB free (%.1f)' % free_gb()
                elif any(r.get('private', 0) > args.max_private * 2 ** 30 for r in sampler.latest.values()):
                    why = 'an X4 over %d GB private' % args.max_private
                elif time.time() - started > args.timeout:
                    why = 'over %d s' % args.timeout
                if why:
                    say('%s: STOP: %s' % (args.name, why))
                    kill_lanes(lanes, x4_only=True)        # the launcher sees its client gone and collects the logs
                    try:
                        host.wait(240)
                    except subprocess.TimeoutExpired:
                        pass
                    break
    finally:
        sampler.stop()
        if why:
            kill_lanes(lanes)
            subprocess.call([sys.executable, str(ROOT / 'tools/x4ls.py'), 'clean'], cwd=ROOT)   # this checkout's session only
        release_locks(slots)
        say('%s: released %s' % (args.name, ','.join(slots)))
    fresh = sorted(set(runs.glob('2*')) - before) if runs.exists() else []
    result = {'name': args.name, 'session': args.session, 'run': str(fresh[-1]) if fresh else None, 'samples': str(samples),
              'stopped': why, 'solo': solo, 'clients': clients}
    (OUT / ('%s.json' % args.name)).write_text(json.dumps(result, indent=1), encoding='utf-8')
    say('%s: run %s, stopped %s' % (args.name, result['run'], why))
    return result


def objects_at(args):
    return [float(x) for x in args.objects_at.split(',') if x.strip()] if args.objects_at else []


def cmd_solo(args):
    run_play(args, ['x4-d'], 3 - args.slot, solo=args.slot)


# Plain X4 (no gate, no probe, no MD of ours) with one UI script of this test: after the load the map opens and its
# camera goes --map-distance metres out over the player's ship, as the mod's ops menu_open and map_zoom do (X4's own
# OpenMenu, SetFocusMapComponent and SetMapTargetDistance); --map-distance 0: the map stays closed.
MAP_LUA = r"""-- memgrow plain X4 map test: no gate, no probe. After the load the map opens, its camera @DIST@ m out over the
-- player's ship (as the mod's test ops menu_open and map_zoom), and stays so.
local ffi=require('ffi')
local C=ffi.C
for _,line in ipairs({'void SetFocusMapComponent(UniverseID holomapid, UniverseID componentid, bool resetplayerpan);',
  'void SetMapTargetDistance(UniverseID holomapid, float distance);','UniverseID GetPlayerObjectID(void);','bool IsStartmenu(void);'}) do
 pcall(ffi.cdef,line)
end
local dist=@DIST@
local start,opened,zooms,last
SetScript('onUpdate',function()
 if dist<=0 then return end
 local ok,menu=pcall(function() return C.IsStartmenu() end)
 if not ok or menu then return end
 local now=getElapsedTime()
 start=start or now
 if not opened and now-start>@OPEN_S@ then
  OpenMenu('MapMenu',{0,0,true},nil);opened=now;zooms=0
  DebugError('[X4LAN] MEMGROW_MAP opened')
 end
 if opened and zooms<3 and now-(last or opened)>2 then
  for _,m in ipairs(type(Menus)=='table' and Menus or {}) do
   if type(m)=='table' and m.name=='MapMenu' and m.holomap and m.holomap~=0 then
    if m.contextMenuMode and m.closeContextMenu then pcall(m.closeContextMenu) end
    C.SetFocusMapComponent(m.holomap,C.GetPlayerObjectID(),true);C.SetMapTargetDistance(m.holomap,dist)
    zooms=zooms+1;last=now;DebugError('[X4LAN] MEMGROW_MAP zoom='..dist)
   end
  end
 end
end)
"""


def map_extension(view, distance, open_s):
    ext = Path(view) / 'extensions' / 'x4memgrow_maptest'
    (ext / 'ui').mkdir(parents=True)
    (ext / 'content.xml').write_text('<?xml version="1.0" encoding="utf-8"?>\n<content id="x4memgrow_maptest" name="memgrow map test" '
                                     'description="test only" author="X4 lockstep" version="100" date="2026-12-02" save="false">\n'
                                     '  <dependency version="900" />\n</content>\n')
    (ext / 'ui.xml').write_text('<?xml version="1.0" encoding="utf-8"?>\n<addon name="x4memgrow_maptest">\n  <environment type="menus">\n'
                                '    <dependency name="ego_detailmonitor" />\n    <file name="ui/memgrow_map.lua" />\n  </environment>\n</addon>\n')
    (ext / 'ui/memgrow_map.lua').write_text(MAP_LUA.replace('@DIST@', str(int(distance))).replace('@OPEN_S@', str(int(open_s))))
    return ext


def cmd_vanilla(args):
    """Plain X4 on x4-d's profile 45853 (index 2): a fresh view of the installation with the official DLCs and the map test's
    UI script only, the save in save_009 loaded from the start menu by Enter (window messages), --minutes sampled."""
    import laptop_run as lr
    import ui_window_input
    import release_check
    import psutil
    from lockstep.launcher import game, profile, session, steam
    if (LOCKS / 'USER-PLAYING.txt').exists():
        raise SystemExit('USER-PLAYING.txt exists: nothing starts')
    if free_gb() < 12:
        raise SystemExit('%.1f GB free: under 12 GB' % free_gb())
    lanes = Path(args.lanes)
    view = lanes / ('vanilla-' + args.name)
    if view.exists():
        raise SystemExit('%s exists' % view)
    pid_profile = 45853
    take_locks(['x4-d'], args.what or 'memory growth, plain X4 %s' % args.name)
    samples = OUT / ('%s-samples.jsonl' % args.name)
    samples.unlink(missing_ok=True)
    samples.with_name(samples.stem + '-maps.jsonl').unlink(missing_ok=True)
    samples.with_name(samples.stem + '-objects.jsonl').unlink(missing_ok=True)
    sampler = Sampler(view, samples, args.every, args.map_every, objects_at(args))
    proc, why = None, None
    try:
        install = Path(args.game) if args.game else game.find_install()
        game.verify_exe(install)
        game.create_view(install, view)
        map_extension(view, args.map_distance, args.open_s)
        extensions = sorted(p.name for p in (view / 'extensions').iterdir())
        if any(not (e.startswith('ego_dlc_') or e == 'x4memgrow_maptest') for e in extensions):
            raise SystemExit('the view has other extensions: %s' % extensions)
        pdir = profile.profile_dir(pid_profile)
        if pdir.exists():
            profile.refuse_in_use(pid_profile)
            profile.remove_tree(pdir)
        width, height = (int(v) for v in args.size.split('x'))
        profile.prepare(pid_profile, game.dlc_ids(view), width, height, args.save)
        say('vanilla %s: view %s, extensions %s, profile %s' % (args.name, view, ', '.join(extensions), pid_profile))
        cmd = [str(view / 'X4.exe'), '-personalfolderid', str(pid_profile), '-skipintro', '-noworkshopsync', '-nocputhrottle',
               '-seed:276944566', '-debug', 'scripts', '-logfile', 'vanilla.log']
        sampler.start()
        session.release_beside(set(), log=say)      # X4's instance mutex in the other launcher clients (never a person's X4)
        proc = subprocess.Popen(cmd, cwd=view, env=steam.client_environment(), startupinfo=session.no_activate_startup())
        session.full_speed(proc)
        release_check.below_normal([proc.pid])
        def place():                   # the window on display 3, never keeping the focus (as x4ls play --never-focus)
            while proc.poll() is None:
                try:
                    session.tile([proc.pid], width, height, 2, 3)
                    session.yield_focus({proc.pid})
                except Exception:      # noqa: BLE001  (no window yet)
                    pass
                time.sleep(0.2)
        threading.Thread(target=place, daemon=True).start()
        tail = lr.LogTail(pdir / 'vanilla.log')
        x4 = psutil.Process(proc.pid)
        deadline = time.time() + 300
        while 'Entering startmenu' not in tail.text:
            tail.read()
            if proc.poll() is not None or time.time() > deadline:
                raise SystemExit('X4 did not reach the start menu (exit %s)' % proc.poll())
            time.sleep(1)
        from lockstep.launcher import instance
        say('vanilla %s: released %d instance mutex handle(s)' % (args.name, instance.release_instance_mutex(proc.pid)))
        time.sleep(15)
        menu_rss, menu_resets = x4.memory_info().rss, tail.resets
        try:
            for _ in range(3):
                say('load: Enter (%s)' % ui_window_input.act(proc.pid, ('key', 0x0d)))
                wait = time.time() + 25
                while time.time() < wait and not (tail.resets > menu_resets or x4.memory_info().rss > menu_rss + 2 ** 30):
                    tail.read()
                    time.sleep(1)
                if tail.resets > menu_resets or x4.memory_info().rss > menu_rss + 2 ** 30:
                    break
        finally:
            ui_window_input.release(proc.pid)
        deadline, loaded = time.time() + 900, None
        while time.time() < deadline and proc.poll() is None:
            tail.read()
            if tail.resets > menu_resets and (tail.stamp or 0) > 1.0:
                loaded = time.time()
                break
            time.sleep(2)
        if not loaded:
            raise SystemExit('the save did not load')
        say('vanilla %s: loaded; %.1f min sampled' % (args.name, args.minutes))
        end = time.time() + args.minutes * 60
        while time.time() < end and proc.poll() is None:
            tail.read()
            if (LOCKS / 'USER-PLAYING.txt').exists():
                why = 'USER-PLAYING.txt appeared'
            elif free_gb() < 5:
                why = 'under 5 GB free'
            elif any(r.get('private', 0) > args.max_private * 2 ** 30 for r in sampler.latest.values()):
                why = 'over %d GB private' % args.max_private
            if why:
                say('vanilla %s: STOP: %s' % (args.name, why))
                break
            time.sleep(2)
        tail.read()
        (OUT / ('%s-vanilla.log' % args.name)).write_text(tail.text[-200000:], encoding='latin-1', errors='replace')
    finally:
        if proc and proc.poll() is None:
            proc.kill()
            proc.wait(60)
        sampler.stop()
        try:
            game.remove_view(view)
        except (SystemExit, OSError) as error:
            say('view not removed: %s' % error)
        release_locks(['x4-d'])
        say('vanilla %s: released x4-d (stopped: %s)' % (args.name, why))
    (OUT / ('%s.json' % args.name)).write_text(json.dumps({'name': args.name, 'kind': 'vanilla', 'save': args.save, 'samples': str(samples),
                                                          'map_distance': args.map_distance, 'stopped': why}, indent=1), encoding='utf-8')


def cmd_pair(args):
    run_play(args, ['x4-a', 'x4-b'], 4, clients=2, net_delay=150)


# ---------------------------------------------------------------------------------------------------------------------
# Reports

def load(path):
    rows = [json.loads(line) for line in Path(path).read_text(encoding='utf-8').splitlines() if line.strip()]
    by = {}
    for r in rows:
        by.setdefault(r['pid'], []).append(r)
    return by


def slope(rows, key, t0, t1):
    sel = [r for r in rows if t0 <= r['t'] <= t1 and key in r]
    if len(sel) < 3:
        return None
    n = len(sel)
    mt = sum(r['t'] for r in sel) / n
    mv = sum(r[key] for r in sel) / n
    num = sum((r['t'] - mt) * (r[key] - mv) for r in sel)
    den = sum((r['t'] - mt) ** 2 for r in sel)
    return num / den if den else None


def cmd_report(args):
    for path in args.samples:
        for pid, rows in load(path).items():
            loaded = [r for r in rows if r['private'] > args.loaded * 2 ** 30]
            if loaded:                     # leave out the end: an X4 being closed gives its memory back
                peak = max(r['private'] for r in loaded)
                last_ok = max(i for i, r in enumerate(loaded) if r['private'] >= 0.9 * peak)
                loaded = loaded[:last_ok + 1]
            if len(loaded) < 3:
                print('%s pid %d: not loaded' % (path, pid))
                continue
            t0 = loaded[0]['t'] + args.skip
            t1 = loaded[-1]['t']
            print('%s pid %d: %.1f min sampled after the load (+%d s)' % (Path(path).name, pid, (t1 - t0) / 60, args.skip))
            first = next(r for r in loaded if r['t'] >= t0)
            last = loaded[-1]
            for key in ('private', 'ws', 'p_lt1m', 'p_1m_64m', 'p_64m_1g', 'p_ge1g', 'mapped', 'image'):
                s = slope(loaded, key, t0, t1)
                print('  %-9s %6.2f -> %6.2f GB   %+7.1f MB/min  (%+6.2f GB/h wall)' % (
                    key, first.get(key, 0) / 2 ** 30, last.get(key, 0) / 2 ** 30, (s or 0) * 60 / 2 ** 20, (s or 0) * 3600 / 2 ** 30))
            print('  allocations %d -> %d, regions %d -> %d' % (first.get('p_count', 0), last.get('p_count', 0), first['regions'], last['regions']))
        maps = Path(path).with_name(Path(path).stem + '-maps.jsonl')
        if maps.exists():
            diff_maps(maps, args.top, args.skip)


def diff_maps(maps, top, skip=60):
    by = {}
    for line in maps.read_text(encoding='utf-8').splitlines():
        r = json.loads(line)
        by.setdefault(r['pid'], []).append(r)
    for pid, snaps in by.items():
        if len(snaps) < 2:
            continue
        big = [s for s in snaps if sum(v[0] for v in s['allocs'].values()) > 6 * 2 ** 30]
        if len(big) < 2:
            continue
        a = next((s for s in big if s['t'] >= big[0]['t'] + skip), big[0])
        b = snaps[-1]
        grew, new, gone = [], [], 0
        for base, (size, kind) in b['allocs'].items():
            old = a['allocs'].get(base)
            if old is None:
                new.append((size, base, kind))
            elif size > old[0]:
                grew.append((size - old[0], base, kind, size))
        for base, (size, kind) in a['allocs'].items():
            if base not in b['allocs']:
                gone += size
        kinds = {MEM_PRIVATE: 'private', MEM_MAPPED: 'mapped', MEM_IMAGE: 'image'}
        print('  pid %d maps %.0f s apart: new allocations %d (%.1f MB), grown %d (%.1f MB), released %.1f MB' % (
            pid, b['t'] - a['t'], len(new), sum(x[0] for x in new) / 2 ** 20, len(grew), sum(x[0] for x in grew) / 2 ** 20, gone / 2 ** 20))
        sizes = {}
        for size, base, kind in new:
            k = (kinds.get(kind, kind), 1 << max(12, (size - 1).bit_length()))
            n, s = sizes.get(k, (0, 0))
            sizes[k] = (n + 1, s + size)
        for (kind, cls), (n, s) in sorted(sizes.items(), key=lambda kv: -kv[1][1])[:top]:
            print('    new %-7s up to %8.1f MB: %5d allocations, %8.1f MB' % (kind, cls / 2 ** 20, n, s / 2 ** 20))
        for d, base, kind, size in sorted(grew, reverse=True)[:top]:
            print('    grew %s %-7s +%.1f MB (now %.1f MB)' % (base, kinds.get(kind, kind), d / 2 ** 20, size / 2 ** 20))


def cmd_objdiff(args):
    for path in args.objects:
        by = {}
        for line in Path(path).read_text(encoding='utf-8').splitlines():
            r = json.loads(line)
            by.setdefault(r['pid'], []).append(r)
        for pid, rows in by.items():
            rows.sort(key=lambda r: r['after_load_s'])
            for a, b in zip(rows, rows[1:]):
                print('%s pid %d: census at +%.0f s and +%.0f s after the load (%.1f / %.1f GB scanned)' % (
                    Path(path).name, pid, a['after_load_s'], b['after_load_s'], a['scanned'] / 2 ** 30, b['scanned'] / 2 ** 30))
                d = sorted(((b['counts'].get(k, 0) - a['counts'].get(k, 0), k) for k in set(a['counts']) | set(b['counts'])), reverse=True)
                for n, k in d[:args.top]:
                    print('  %+9d  (%9d -> %9d)  %s' % (n, a['counts'].get(k, 0), b['counts'].get(k, 0), k))
                print('  ... fewest:', ', '.join('%s %+d' % (k, n) for n, k in d[-5:]))


def peek(pid, base, limit=64 << 20):
    """One allocation of a process: its regions, and of its committed bytes (up to limit): zero pages, the vtables found
    (classes), the most common printable strings."""
    import numpy as np
    vt = vtable_map()
    ib = image_base(pid)
    h = K.OpenProcess(0x0400 | 0x0010, False, pid)
    K.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    m, at, regions, data = MBI(), base, [], bytearray()
    try:
        while K.VirtualQueryEx(h, at, ctypes.byref(m), ctypes.sizeof(m)) and m.AllocationBase == base:
            regions.append((m.BaseAddress, m.RegionSize, m.State, m.Protect, m.Type, m.AllocationProtect))
            if m.State == MEM_COMMIT and len(data) < limit:
                n = min(m.RegionSize, limit - len(data))
                buf, got = ctypes.create_string_buffer(n), ctypes.c_size_t()
                if K.ReadProcessMemory(h, m.BaseAddress, buf, n, ctypes.byref(got)):
                    data += buf.raw[:got.value]
            at = m.BaseAddress + m.RegionSize
    finally:
        K.CloseHandle(h)
    committed = sum(r[1] for r in regions if r[2] == MEM_COMMIT)
    print('allocation %x: %d regions, %.1f MB reserved, %.1f MB committed, protect %x/%x' % (
        base, len(regions), sum(r[1] for r in regions) / 2 ** 20, committed / 2 ** 20, regions[0][5] if regions else 0, regions[0][3] if regions else 0))
    words = np.frombuffer(bytes(data[:len(data) - len(data) % 4096]), dtype=np.uint64)
    if words.size:
        pages = words.reshape(-1, 512)
        print('  read %.1f MB: %d of %d pages all zero' % (len(data) / 2 ** 20, int((~pages.any(axis=1)).sum()), pages.shape[0]))
        cls = {}
        for v in words[(words >= ib) & (words < ib + 0x4000000)].tolist():
            if v - ib in vt:
                cls[vt[v - ib]] = cls.get(vt[v - ib], 0) + 1
        print('  vtables: ' + ', '.join('%s %d' % kv for kv in sorted(cls.items(), key=lambda kv: -kv[1])[:12]))
        f32 = np.frombuffer(bytes(data[:len(data) - len(data) % 4]), dtype=np.float32)
        finite = f32[np.isfinite(f32)]
        print('  as float32: %.0f%% finite, %.0f%% in -1e5..1e5 and not 0' % (100 * finite.size / max(1, f32.size),
              100 * float(((finite > -1e5) & (finite < 1e5) & (finite != 0)).sum()) / max(1, f32.size)))
    strings = {}
    for hit in re.findall(rb'[ -~]{8,80}', bytes(data)):
        strings[hit] = strings.get(hit, 0) + 1
    for text, n in sorted(strings.items(), key=lambda kv: -kv[1])[:15]:
        print('  %6d  %s' % (n, text[:80].decode('latin-1')))


def peek_new(pid, seconds, sample=40):
    """The allocations that appear in `seconds` (two address maps), summed by size, and the content of up to `sample` of
    them (peek): what the new memory holds."""
    import numpy as np
    a, _ = address_space(pid)
    time.sleep(seconds)
    b, _ = address_space(pid)
    new = sorted(((size, base) for base, (size, kind) in b.items() if base not in a and kind == MEM_PRIVATE), reverse=True)
    grown = sorted(((size - a[base][0], base) for base, (size, kind) in b.items() if base in a and size > a[base][0]), reverse=True)
    print('pid %d, %d s: %d new private allocations (%.1f MB), %d grown (+%.1f MB)' % (
        pid, seconds, len(new), sum(x for x, _ in new) / 2 ** 20, len(grown), sum(x for x, _ in grown) / 2 ** 20))
    vt, ib = vtable_map(), image_base(pid)
    h = K.OpenProcess(0x0400 | 0x0010, False, pid)
    K.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    zero = total = finite = 0
    cls, strings = {}, {}
    try:
        for size, base in new[:sample]:
            buf, got = ctypes.create_string_buffer(size), ctypes.c_size_t()
            if not K.ReadProcessMemory(h, base, buf, size, ctypes.byref(got)) or got.value < 4096:
                continue
            raw = buf.raw[:got.value - got.value % 4096]
            words = np.frombuffer(raw, dtype=np.uint64)
            zero += int((~words.reshape(-1, 512).any(axis=1)).sum())
            total += len(raw) // 4096
            for v in words[(words >= ib) & (words < ib + 0x4000000)].tolist():
                if v - ib in vt:
                    cls[vt[v - ib]] = cls.get(vt[v - ib], 0) + 1
            f32 = np.frombuffer(raw, dtype=np.float32)
            finite += int(((np.abs(f32) > 1e-3) & (np.abs(f32) < 1e6)).sum())
            for hit in re.findall(rb'[ -~]{8,60}', raw):
                strings[hit] = strings.get(hit, 0) + 1
    finally:
        K.CloseHandle(h)
    if total:
        print('  sampled %d pages: %.0f%% all zero, %.0f%% of words plausible floats' % (total, 100 * zero / total, 100 * finite / (total * 1024)))
    print('  vtables: ' + ', '.join('%s %d' % kv for kv in sorted(cls.items(), key=lambda kv: -kv[1])[:15]))
    for text, n in sorted(strings.items(), key=lambda kv: -kv[1])[:20]:
        print('  %6d  %s' % (n, text.decode('latin-1')))


MEM_ROW = re.compile(r'NATIVE_GATE MEMORY tick=(\d+) lua_kb=(\S+) (.*)')


def cmd_rows(args):
    for path in args.logs:
        rows = []
        with open(path, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = MEM_ROW.search(line)
                if m:
                    vals = dict(kv.split('=', 1) for kv in m[3].split() if '=' in kv)
                    rows.append((int(m[1]), m[2], vals))
        print('%s: %d MEMORY rows' % (path, len(rows)))
        for tick, lua_kb, v in rows:
            g = lambda k: int(v.get(k, 0)) / 2 ** 20   # noqa: E731
            print('  tick %6d  private %8.0f MB  ws %8.0f MB  lua %7s KB  gate heap %7.1f MB (%s blocks)  gate virtual %7.1f MB (%s)' % (
                tick, g('private'), g('ws'), lua_kb, g('heap'), v.get('heap_n'), g('virtual'), v.get('virtual_n')))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)
    o = sub.add_parser('overlay')
    o.add_argument('--name', required=True)
    o.add_argument('--dll', required=True)
    o.add_argument('--session-dir', required=True, help="a kit's ready-made session (session-save.xml.gz, session.json)")
    o.add_argument('--plan', default='map', choices=('map', 'mapnear', 'mapunknown', 'known', 'still', 'map2', 'map2near', 'mapstill', 'fly', 'fly2', 'map2fly', 'far', 'flyfollow'))
    o.add_argument('--minutes', type=float, default=6)
    o.add_argument('--save-every', type=float, default=0)
    o.add_argument('--memory-rows', type=int, default=300)
    o.add_argument('--set', action='append', default=[])
    for name, fn in (('solo', cmd_solo), ('pair', cmd_pair)):
        r = sub.add_parser(name)
        r.set_defaults(fn=fn)
        r.add_argument('--name', required=True)
        r.add_argument('--session', required=True, help='a folder of .local/memgrow/sessions (memgrow.py overlay)')
        r.add_argument('--lanes', default='C:/x4ls-lanes-memgrow')
        r.add_argument('--size', default='960x540')
        r.add_argument('--every', type=float, default=10)
        r.add_argument('--map-every', type=float, default=30)
        r.add_argument('--max-private', type=int, default=22)
        r.add_argument('--timeout', type=int, default=1800)
        r.add_argument('--what')
        r.add_argument('--game', default=PINNED if Path(PINNED).exists() else None, help='the X4 installation (default the pinned 9.00 copy)')
        r.add_argument('--objects-at', default='60,200,400', help='seconds after a client passed 6 GB: object censuses')
        r.add_argument('--keep-saves', type=int, help="x4ls play --keep-saves N (the overlay's periodic saves into RUN/saves)")
        if name == 'solo':
            r.add_argument('--slot', type=int, default=1)
    v = sub.add_parser('vanilla')
    v.set_defaults(fn=cmd_vanilla)
    v.add_argument('--name', required=True)
    v.add_argument('--save', required=True, help='a plain X4 save (x4ls continue of a run save: its session-save.xml.gz)')
    v.add_argument('--map-distance', type=float, default=3000000)
    v.add_argument('--open-s', type=float, default=20, help='seconds after the load before the map opens')
    v.add_argument('--minutes', type=float, default=6)
    v.add_argument('--lanes', default='C:/x4ls-lanes-memgrow')
    v.add_argument('--size', default='960x540')
    v.add_argument('--every', type=float, default=10)
    v.add_argument('--map-every', type=float, default=30)
    v.add_argument('--max-private', type=int, default=22)
    v.add_argument('--what')
    v.add_argument('--game', default=PINNED if Path(PINNED).exists() else None)
    v.add_argument('--objects-at', default='60,200,400')
    rep = sub.add_parser('report')
    rep.add_argument('samples', nargs='+')
    rep.add_argument('--loaded', type=float, default=6, help='GB private from which a client counts as loaded')
    rep.add_argument('--skip', type=float, default=30, help='seconds after the load left out')
    rep.add_argument('--top', type=int, default=10)
    ob = sub.add_parser('objdiff')
    ob.add_argument('objects', nargs='+', help='SAMPLES-objects.jsonl files')
    ob.add_argument('--top', type=int, default=25)
    oc = sub.add_parser('objects')
    oc.add_argument('--pid', type=int, required=True)
    oc.add_argument('--top', type=int, default=30)
    pk = sub.add_parser('peek')
    pk.add_argument('--pid', type=int, required=True)
    pk.add_argument('--base', required=True, help='an allocation base (hex)')
    pn = sub.add_parser('peeknew')
    pn.add_argument('--pid', type=int, required=True)
    pn.add_argument('--seconds', type=float, default=60)
    pn.add_argument('--sample', type=int, default=40)
    rw = sub.add_parser('rows')
    rw.add_argument('logs', nargs='+')
    args = p.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if args.cmd == 'overlay':
        return make_overlay(args)
    if args.cmd == 'report':
        return cmd_report(args)
    if args.cmd == 'objdiff':
        return cmd_objdiff(args)
    if args.cmd == 'objects':
        counts, scanned = objects(args.pid, vtable_map())
        print('%.2f GB scanned' % (scanned / 2 ** 30))
        for cls, n in sorted(counts.items(), key=lambda kv: -kv[1])[:args.top]:
            print('  %9d  %s' % (n, cls))
        return 0
    if args.cmd == 'peeknew':
        return peek_new(args.pid, args.seconds, args.sample)
    if args.cmd == 'peek':
        return peek(args.pid, int(args.base, 16))
    if args.cmd == 'rows':
        return cmd_rows(args)
    return args.fn(args)


if __name__ == '__main__':
    sys.exit(main())
