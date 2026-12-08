"""Performance against plain X4 for the public stats: three scenes from one save, the mod (one client, two clients) and
plain X4 (no extension of ours, no gate) on this PC, the same window size and launcher config.

    python tools/dev/perf_stats.py modded --dll DLL --session-dir KIT_SESSION --name pair [--solo 1] [--set native_gate_KEY=V]
    python tools/dev/perf_stats.py vanilla --save SAVE --name v-quiet --profile 45857 [--minutes 3]
    python tools/dev/perf_stats.py report RUN.json [RUN.json ...] --csv OUT.csv

The scenes (one modded run plays them in order; ticks at the session's 30 Hz):
  quiet   2400: slot 1's ship 100 km out in a quiet sector (cluster_31_sector001: 11 ships, 5 stations at the start)
  wharf   7800: 3 km in front of the Argon wharf AVK-777 in Argon Prime (the save's ID 0x1b820)
  battle 13200: back in the quiet sector, 62 ships (Terran fighters and corvettes against Xenon fighters, corvettes and a
                destroyer, the release check's perf_plan_battle set around each slot's ship)
Slot 2's ship goes 400 m beside slot 1's after each move (canonical slot_near: also in a --solo run, where the relay
stands in for it). Measured windows: 600 ticks after a scene starts until its end, less 300 ticks around the periodic
save in its middle. Periodic saves every 1.5 minutes (2700 ticks): the one 300 ticks into each scene is that scene's
save for plain X4 (`x4ls continue` makes its one-player copy).

Every second the sampler records each X4 of the run (found by its executable's folder): processor time, each thread's
processor time and description, working set and private bytes, X4's own frame count ([[X4.exe+0x6cf1578]+0x238], the
figure its fps counter reads; presentation/render/render_midstep.h) and game time (TimerBase, laptop_run.X4Clock), and the relay's
tick. A second thread reads the frame count every 0.5 ms: the time of every frame (screen frames; plain X4's frames are its
simulation steps). Everything is read only (ReadProcessMemory, thread queries)."""
import argparse
import csv
import json

import statistics

import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT / 'src'), str(HERE)]
import release_check as rc          # noqa: E402
import relay_hitches                 # noqa: E402
import laptop_run as lr             # noqa: E402

FRAME_PTR_RVA, FRAME_COUNT = 0x6cf1578, 0x238
QUIET = 'cluster_31_sector001_macro'
WHARF = '000000000001b820'          # AVK-777, Argon Prime (discover 2p session save of 0.23.0)
STOP = 0x7b
SCENES = [('quiet', 2400), ('wharf', 7800), ('battle', 13200)]
SCENE_TICKS = 5400
SAVE_EVERY = 2700
END_TICK = 13200 + SCENE_TICKS + 300
# 'battle': the battle scene alone, from tick BATTLE_ONLY (a ~6-minute run for A/B turns; the same spawns around the ships)
PLANS = {'full': SCENES, 'battle': [('battle', 900)]}
PLAN = 'full'


def use_plan(name):
    """Select the scenes of a plan (the overlay records it in the session folder as plan.txt)."""
    global SCENES, END_TICK, PLAN
    SCENES, PLAN = PLANS[name], name
    END_TICK = SCENES[-1][1] + SCENE_TICKS + 300
BATTLE = [('Katana', 'terran', 'ter_m_corvette_01_a', 1500, 3), ('Kukri', 'terran', 'ter_s_fighter_01_a', 1400, 6),
          ('Gladius', 'terran', 'ter_s_heavyfighter_01_a', 1600, 4), ('Raider', 'xenon', 'xen_s_fighter_01_a', 2600, 8),
          ('Hunter', 'xenon', 'xen_s_fighter_02_a', 2900, 6), ('Reaver', 'xenon', 'xen_m_corvette_01_a', 3300, 3),
          ('Devastator', 'xenon', 'xen_xl_destroyer_01_a', 5000, 1)]


def windows():
    """[(scene, first, last, (skip_first, skip_last))]: the measured ticks of each scene."""
    out = []
    for name, start in SCENES:
        save = start + SCENE_TICKS // 2 + 300          # the save in the scene's middle (a multiple of SAVE_EVERY)
        out.append((name, start + 600, start + SCENE_TICKS - 100, (save - 150, save + 150)))
    return out


def plan(players=2):
    """Every slot's list (the canonical rows in every list; slot 1's own moves in its list only)."""
    shared = []
    at = dict(SCENES)
    if 'quiet' in at:
        q = at['quiet']
        shared += [[q, 'hostile', 1, 'Nobody', 'xenon', 'xen_s_fighter_01_a', 3000, 0, None, QUIET, 60], [q + 60, 'slot_near', 2, 1, 400]]
    w = at.get('wharf')
    if w is not None:
        shared += [[w + 60, 'slot_near', 2, 1, 400]]
    b = at['battle']
    first = True
    for slot in (1, 2):
        for i, (name, faction, macro, metres, count) in enumerate(BATTLE):
            row = [b + 30 * (slot - 1) + 2 * i, 'hostile', slot, name, faction, macro, metres, count, None, QUIET if first else None, 60]
            first = False
            shared.append(row)
        if slot == 1:
            shared.append([b + 20, 'slot_near', 2, 1, 400])
    own1 = [[w, 'goto_obj', WHARF, 3000], [w + 20, 'input', 'action', STOP, 0]] if w is not None else []
    lists = []
    for k in range(1, players + 1):
        rows = shared + (own1 if k == 1 else ([[w + 80, 'input', 'action', STOP, 0]] if w is not None else []))
        lists.append(sorted(rows, key=lambda e: e[0]))
    return lists


# ---------------------------------------------------------------------------------------------------------------------
# Sampling

class Reader:
    """X4's frame count and game time of one process (read only)."""

    def __init__(self, pid):
        self.clock = lr.X4Clock(pid)
        self.frame = None

    def frames(self):
        try:
            if not self.frame:
                import ctypes
                p = ctypes.c_uint64()
                got = ctypes.c_size_t()
                if self.clock.k.ReadProcessMemory(self.clock.h, self.clock.base + FRAME_PTR_RVA, ctypes.byref(p), 8, ctypes.byref(got)) and p.value:
                    self.frame = p.value
                else:
                    return None
            import ctypes
            v, got = ctypes.c_uint32(), ctypes.c_size_t()
            if self.clock.k.ReadProcessMemory(self.clock.h, self.frame + FRAME_COUNT, ctypes.byref(v), 4, ctypes.byref(got)):
                return v.value
        except OSError:
            pass
        return None

    def game(self):
        try:
            return self.clock.read()[0]
        except OSError:
            return None


class Sampler(threading.Thread):
    """Every second: each X4 whose executable lies under `folder`; a frame poller per process."""

    def __init__(self, folder, out, run_dir=None):
        super().__init__(daemon=True)
        self.folder, self.out, self.run_dir = str(folder).lower().replace('/', '\\'), Path(out), run_dir
        self.stop_flag = threading.Event()
        self.procs, self.pollers, self.descs = {}, {}, {}

    def find(self):
        import psutil
        for p in psutil.process_iter(['pid', 'name', 'exe']):
            # the lanes folder a whole path component: not another run's lanes that only begin with it (5 Dec)
            if (p.info.get('name') or '').lower() == 'x4.exe' and lr.names_folder(p.info.get('exe') or '', self.folder):
                if p.pid not in self.procs:
                    try:
                        self.procs[p.pid] = (p, Reader(p.pid), lr.module_size(p.pid, lr.X4Clock(p.pid).base))
                    except OSError:
                        continue
                    poller = FramePoller(p.pid, self.out.with_name(self.out.stem + '-frames-%d.json' % p.pid))
                    poller.start()
                    self.pollers[p.pid] = poller

    def run(self):
        import psutil
        with open(self.out, 'a', encoding='utf-8') as f:
            while not self.stop_flag.is_set():
                self.find()
                tick = rc.last_relay_tick(self.run_dir()) if callable(self.run_dir) and self.run_dir() else None
                for pid, (p, reader, size) in list(self.procs.items()):
                    try:
                        t0 = time.perf_counter()
                        cpu = p.cpu_times()
                        mem = p.memory_info()
                        threads = {}
                        for th in p.threads():
                            threads[th.id] = round(th.user_time + th.system_time, 4)
                            if th.id not in self.descs:
                                self.descs[th.id] = lr.thread_facts(th.id, reader.clock.base, size)
                                f.write(json.dumps({'pid': pid, 'tid': th.id, 'start': self.descs[th.id][0], 'desc': self.descs[th.id][1]}) + '\n')
                        f.write(json.dumps({'pid': pid, 't': round(time.time(), 3), 'pc': round(t0, 4), 'tick': tick,
                                            'cpu': round(cpu.user + cpu.system, 3), 'ws': mem.rss, 'private': getattr(mem, 'private', 0),
                                            'frames': reader.frames(), 'game': reader.game(), 'threads': threads}) + '\n')
                    except (psutil.Error, OSError):
                        self.procs.pop(pid, None)
                f.flush()
                self.stop_flag.wait(1.0)
        for poller in self.pollers.values():
            poller.stop_flag.set()
            poller.join(5)

    def stop(self):
        self.stop_flag.set()
        self.join(30)


class FramePoller(threading.Thread):
    """The time (perf_counter) of every change of X4's frame count, read every 0.5 ms."""

    def __init__(self, pid, out):
        super().__init__(daemon=True)
        self.pid, self.out = pid, out
        self.stop_flag = threading.Event()

    def run(self):
        try:
            reader = Reader(self.pid)
        except OSError:
            return
        stamps, last = [], None
        pc = time.perf_counter
        while not self.stop_flag.is_set():
            v = reader.frames()
            if v is None:
                if stamps and not self.alive():
                    break
                time.sleep(0.5)
                continue
            if v != last:
                stamps.append((round(pc(), 5), v))
                last = v
            time.sleep(0.0005)
            if len(stamps) % 20000 == 0 and stamps and not self.alive():
                break
        Path(self.out).write_text(json.dumps(stamps), encoding='utf-8')

    def alive(self):
        import psutil
        return psutil.pid_exists(self.pid)


# ---------------------------------------------------------------------------------------------------------------------
# Runs

def run_modded(args):
    repo = ROOT
    out = ROOT / '.local/perf/sessions' / args.session      # made by `overlay` (tools/build_play_overlay.py)
    if not (out / 'overlay').exists():
        raise SystemExit('no overlay %s: run perf_stats.py overlay first' % out)
    use_plan((out / 'plan.txt').read_text(encoding='utf-8').strip() if (out / 'plan.txt').exists() else 'full')
    lanes = args.lanes
    holder = {}
    before = set((repo / '.local/runs').glob('2*')) if (repo / '.local/runs').exists() else set()

    def run_dir():
        if 'dir' not in holder and (repo / '.local/runs').exists():
            fresh = sorted(set((repo / '.local/runs').glob('2*')) - before)
            if fresh:
                holder['dir'] = fresh[-1]
        return holder.get('dir')
    samples = ROOT / '.local/perf' / ('%s-samples.jsonl' % args.name)
    samples.unlink(missing_ok=True)
    sampler = Sampler(lanes, samples, run_dir)
    sampler.start()
    real = rc.launcher

    def launcher(repo_, *a):
        cmd = real(repo_, *a)
        return cmd + ['--keep-saves', '10'] if a and a[0] == 'play' else cmd
    rc.launcher = launcher
    try:
        run = rc.play_once(repo, out / 'overlay', out / 'session-save.xml.gz', rc.Lane(lanes, 3, args.size), 'perfstats-' + args.name,
                           args.first_profile, clients=None if args.solo else 2, solo=args.solo, timeout=int(END_TICK / 30 * 3 + 900),
                           allowed={45855, 45856, 45857, 45858, 45853})
    finally:
        rc.launcher = real
        sampler.stop()
    result = {'kind': 'modded', 'name': args.name, 'plan': PLAN, 'run': str(run), 'samples': str(samples), 'solo': args.solo, 'set': args.set,
              'dll': args.dll, 'dll_sha': rc.file_sha(args.dll)[:8], 'other_x4': rc.other_x4_seen(run, 0, None)}
    (ROOT / '.local/perf' / ('%s.json' % args.name)).write_text(json.dumps(result, indent=1), encoding='utf-8')
    print(json.dumps(result, indent=1))


def make_overlay(args):
    """A play overlay of the kit session's start save with this DLL, the scene plan, the timing rows and the periodic saves
    (the recipe of the kit's own overlay: coop, the same Lua block and join mode)."""
    import shutil
    sess, out = Path(args.session_dir), ROOT / '.local/perf/sessions' / args.name
    use_plan(args.plan)
    out.mkdir(parents=True, exist_ok=False)
    (out / 'plan.txt').write_text(args.plan, encoding='utf-8')
    shutil.copyfile(sess / 'session-save.xml.gz', out / 'session-save.xml.gz')
    sets = list(rc.PERF_SETS) + ['native_gate_ui_replay_script=' + rc.lua(plan(2))] + list(args.set)
    cmd = [sys.executable, str(ROOT / 'tools/build_play_overlay.py'), '--snapshot', str(out / 'session-save.xml.gz'), '--gate-dll',
           str(Path(args.dll).resolve()), '--out', str(out / 'overlay'), '--players', '2', '--mode', 'coop', '--minutes',
           str(round(END_TICK / 1800 + 0.2, 2)), '--lua-block', 'Pause,Unpause,SaveGame,LoadGame', '--join-mode', 'report',
           '--save-every', str(SAVE_EVERY / 1800), '--session', str(sess / 'session.json')]
    for item in sets:
        cmd += ['--set', item]
    return rc.run_logged(cmd, ROOT, str(out) + '.log')


def run_vanilla(args):
    job = ROOT / '.local/perf' / args.name
    job.mkdir(parents=True, exist_ok=True)
    view = Path(args.lanes) / args.name
    samples = ROOT / '.local/perf' / ('%s-samples.jsonl' % args.name)
    samples.unlink(missing_ok=True)
    sampler = Sampler(view, samples)
    sampler.start()
    from lockstep.launcher import session as ls_session
    width, height = (int(x) for x in args.size.split('x'))

    def place():                       # the window on display 3, never keeping the focus (as x4ls play --never-focus)
        while not sampler.stop_flag.is_set():
            pids = list(sampler.procs)
            try:
                if pids:
                    ls_session.tile(pids, width, height, 2, 3)
                    ls_session.yield_focus(set(pids))
            except Exception:
                pass
            time.sleep(0.1)
    threading.Thread(target=place, daemon=True).start()
    from lockstep.launcher import profile as ls_profile
    pdir = ls_profile.profile_dir(args.profile)       # a disposable launcher profile of a held slot, made fresh (its old
    if pdir.exists():                                 # saves would be what Continue loads)
        ls_profile.refuse_in_use(args.profile)
        ls_profile.remove_tree(pdir)
    spec = {'tree': str(ROOT), 'view': str(view), 'profile': args.profile, 'snapshot': args.save, 'minutes': args.minutes,
            'size': args.size, 'reuse_profile': True, 'settle_s': args.settle}
    try:
        code = lr.vanilla_main(spec, job)
    finally:
        sampler.stop()
        try:
            from lockstep.launcher import game
            game.remove_view(view)
        except (SystemExit, OSError) as error:
            print('view not removed: %s' % error)
    v = json.loads((job / 'vanilla.json').read_text(encoding='utf-8'))
    result = {'kind': 'vanilla', 'name': args.name, 'job': str(job), 'samples': str(samples), 'window': v.get('window'),
              'cpu_s': v.get('cpu_s'), 'game_rate': v.get('game_rate'), 'modules_of_ours': v.get('modules_of_ours'),
              'x4lan_rows': v.get('x4lan_rows'), 'save': args.save, 'other_x4': others_now()}
    (ROOT / '.local/perf' / ('%s.json' % args.name)).write_text(json.dumps(result, indent=1), encoding='utf-8')
    print(json.dumps(result, indent=1))
    return code


def others_now():
    return [cmd[:100] for _, cmd in rc.other_x4_now()]


# ---------------------------------------------------------------------------------------------------------------------
# Report

GROUPS = (('JobThread', 'job threads'), ('Movement', 'movement worker'), ('Gravidar', 'gravidar'),
          ('MassTraffic', 'mass traffic'), ('Pathing', 'pathing manager'))


def group(desc, tid=None, main_tid=None):
    if (desc or '').startswith('Main('):
        return 'main thread'
    for key, name in GROUPS:
        if key.lower() in (desc or '').lower():
            return name
    return 'other'


def load_samples(path):
    descs, rows = {}, []
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        r = json.loads(line)
        if 'tid' in r:
            descs[(r['pid'], r['tid'])] = r['desc']
        else:
            rows.append(r)
    return descs, rows


def q(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(p * (len(values) - 1) + 0.5))] if values else None


def window_stats(rows, descs, pid, sel, frames_path, skip=None):
    """Process figures over the samples `sel` selects, summed over consecutive sample pairs; skip(a, b) leaves a pair out
    (a periodic save in it: X4 stands still for about 3 s)."""
    mine = [r for r in rows if r['pid'] == pid and sel(r)]
    if len(mine) < 3:
        return None
    pairs = [(a, b) for a, b in zip(mine, mine[1:]) if not (skip and skip(a, b))]
    if not pairs:
        return None
    wall = sum(b['pc'] - a['pc'] for a, b in pairs)
    cpu = sum(b['cpu'] - a['cpu'] for a, b in pairs)
    ticks = sum(b['tick'] - a['tick'] for a, b in pairs) if all(a.get('tick') is not None and b.get('tick') is not None for a, b in pairs) else None
    game = sum(b['game'] - a['game'] for a, b in pairs) if all(a.get('game') is not None and b.get('game') is not None for a, b in pairs) else None
    per = {}
    for a, b in pairs:
        for tid, c in b['threads'].items():
            if tid in a['threads']:
                per[tid] = per.get(tid, 0) + c - a['threads'][tid]
    groups, by_desc = {}, {}
    for tid, c in per.items():
        d = descs.get((pid, int(tid)))
        g = group(d)
        groups[g] = groups.get(g, 0) + c
        d = (d or '?').rstrip('0123456789 #')
        by_desc[d] = by_desc.get(d, 0) + c
    # X4's figure counts the frames of the current second (it starts again at each second): every change is a frame,
    # a rise by n is n frames (the poller missed n - 1), a fall is the new second's first frames (its value)
    count, span, intervals = 0, 0.0, []
    try:
        stamps = json.loads(Path(frames_path).read_text(encoding='utf-8'))
        import bisect
        times = [x[0] for x in stamps]
        for a, b in pairs:
            inside = stamps[bisect.bisect_left(times, a['pc']):bisect.bisect_right(times, b['pc'])]
            for x, y in zip(inside, inside[1:]):
                n = y[1] - x[1] if y[1] > x[1] else max(1, y[1])
                count += n
                intervals += [(y[0] - x[0]) * 1000 / n] * n
            if len(inside) > 1:
                span += inside[-1][0] - inside[0][0]
    except (OSError, ValueError):
        pass
    return {'wall_s': wall, 'cpu_s': cpu, 'cores': cpu / wall, 'ticks': ticks, 'fps': count / span if span else None,
            'frame_ms_median': q(intervals, 0.5), 'frame_ms_p95': q(intervals, 0.95), 'frame_ms_max': max(intervals) if intervals else None,
            'game_rate': game / wall if game is not None else None, 'ws_gb': statistics.fmean(r['ws'] for r in mine) / 2 ** 30,
            'ws_max_gb': max(r['ws'] for r in mine) / 2 ** 30, 'private_gb': statistics.fmean(r['private'] for r in mine) / 2 ** 30,
            'threads_cores': {g: v / wall for g, v in sorted(groups.items(), key=lambda kv: -kv[1])},
            'thread_count': len(per), 'by_desc': {d: round(v / wall, 3) for d, v in sorted(by_desc.items(), key=lambda kv: -kv[1])[:12]}}


def save_ticks(run):
    """The ticks of the run's periodic saves (RUN/saves/c1-t<T>.xml.gz, and every PERIODIC_SAVE saved row of a client log)."""
    import re
    ticks = {int(re.search(r't(\d+)', f.name)[1]) for f in (Path(run) / 'saves').glob('c*-t*.xml.gz')}
    for log in rc.client_logs(run).values():
        try:
            ticks |= {int(t) for t in re.findall(r'PERIODIC_SAVE saved tick=(\d+)', Path(log).read_text(encoding='utf-8', errors='replace'))}
        except OSError:
            pass
    return sorted(ticks)


def report_modded(result):
    use_plan(result.get('plan', 'full'))
    run = Path(result['run'])
    descs, rows = load_samples(result['samples'])
    at = relay_hitches.release_times(run)   # the full report's, else the input journal's (a light checkpoint)
    logs = rc.client_logs(run)
    out = []
    pids = sorted({r['pid'] for r in rows})
    saves = save_ticks(run)
    near = lambda t: any(s - 30 <= t <= s + 150 for s in saves)   # noqa: E731  (the save's stand-still and its catch-up)
    for scene, first, last, _ in windows():
        ticks = [t for t in sorted(at) if first <= t <= last and t - 1 in at and not near(t)]
        steps = [(at[t] - at[t - 1]) * 1000 for t in ticks]
        rate = len(steps) / (sum(steps) / 1000) if steps else None
        for k, pid in enumerate(pids, 1):
            st = window_stats(rows, descs, pid, lambda r: r.get('tick') is not None and first <= r['tick'] <= last, Path(result['samples']).with_name(
                Path(result['samples']).stem + '-frames-%d.json' % pid), skip=lambda a, b: any(a['tick'] - 30 <= s <= b['tick'] + 150 for s in saves))
            if not st:
                continue
            slot = result['solo'] or k
            prof = rc.perf_profile(logs[slot], run, first, last) if slot in logs else {}
            tim = prof.get('timing') or {}
            sim, pre = tim.get('FRAME_TIMING.sim_us'), tim.get('FRAME_TIMING.pre_us')
            game_s_per_wall = rate / 30 if rate else None
            out.append(dict(config=result['name'], scene=scene, client=slot, steps_per_s=rate, step_ms_median=q(steps, 0.5),
                            step_ms_p95=q(steps, 0.95), step_ms_max=max(steps) if steps else None,
                            cpu_ms_per_step=st['cpu_s'] * 1000 / st['ticks'] if st['ticks'] else None,
                            cpu_s_per_game_s=st['cores'] / game_s_per_wall if game_s_per_wall else None, cores=st['cores'],
                            screen_fps=st['fps'], frame_ms_median=st['frame_ms_median'], frame_ms_p95=st['frame_ms_p95'],
                            frame_ms_max=st['frame_ms_max'], game_rate=game_s_per_wall, ws_gb=st['ws_gb'], private_gb=st['private_gb'],
                            sim_ms=sim / 1000 if sim else None, gate_pre_ms=pre / 1000 if pre is not None else None,
                            gate_share=(pre / (sim + pre)) if sim and pre is not None else None,
                            threads=st['threads_cores'], by_desc=st['by_desc'], timing={k2: v for k2, v in tim.items() if k2.endswith('_us')}))
    return out


def report_vanilla(result):
    descs, rows = load_samples(result['samples'])
    w = result['window']
    pids = sorted({r['pid'] for r in rows})
    out = []
    for pid in pids:
        st = window_stats(rows, descs, pid, lambda r: w['t0'] <= r['t'] <= w['t1'], Path(result['samples']).with_name(
            Path(result['samples']).stem + '-frames-%d.json' % pid))
        if not st:
            continue
        fps = st['fps']
        out.append(dict(config='vanilla', scene=result['name'].split('-')[-1], client=1, steps_per_s=fps,
                        step_ms_median=st['frame_ms_median'], step_ms_p95=st['frame_ms_p95'], step_ms_max=st['frame_ms_max'],
                        cpu_ms_per_step=st['cores'] * 1000 / fps if fps else None,
                        cpu_s_per_game_s=st['cores'] / st['game_rate'] if st['game_rate'] else None, cores=st['cores'],
                        screen_fps=fps, frame_ms_median=st['frame_ms_median'], frame_ms_p95=st['frame_ms_p95'],
                        frame_ms_max=st['frame_ms_max'], game_rate=st['game_rate'], ws_gb=st['ws_gb'], private_gb=st['private_gb'],
                        sim_ms=None, gate_pre_ms=None, gate_share=None, threads=st['threads_cores'], by_desc=st['by_desc'], timing={}))
    return out


def report(args):
    rows = []
    for path in args.results:
        result = json.loads(Path(path).read_text(encoding='utf-8'))
        rows += report_modded(result) if result['kind'] == 'modded' else report_vanilla(result)
    keys = ['config', 'scene', 'client', 'steps_per_s', 'step_ms_median', 'step_ms_p95', 'step_ms_max', 'cpu_ms_per_step',
            'cpu_s_per_game_s', 'cores', 'screen_fps', 'frame_ms_median', 'frame_ms_p95', 'frame_ms_max', 'game_rate', 'ws_gb',
            'private_gb', 'sim_ms', 'gate_pre_ms', 'gate_share']
    groups = ['main thread', 'movement worker', 'job threads', 'pathing manager', 'gravidar', 'mass traffic', 'other']
    if args.csv:
        with open(args.csv, 'w', newline='', encoding='utf-8') as f:
            w = csv.writer(f)
            w.writerow(keys + ['cores_' + g.replace(' ', '_') for g in groups])
            for r in rows:
                w.writerow([round(r[k], 3) if isinstance(r[k], float) else r[k] for k in keys] +
                           [round(r['threads'].get(g, 0), 3) for g in groups])
    for r in rows:
        print('%-10s %-7s c%d  %5.1f steps/s  step %5.1f/%5.1f/%6.1f ms  cpu %5.1f ms/step %4.2f s/game-s  %4.2f cores  fps %5.1f  '
              'frame %5.1f/%5.1f ms  game %4.2fx  ws %4.1f GB  sim %s pre %s  | %s' % (
                  r['config'], r['scene'], r['client'], r['steps_per_s'] or 0, r['step_ms_median'] or 0, r['step_ms_p95'] or 0,
                  r['step_ms_max'] or 0, r['cpu_ms_per_step'] or 0, r['cpu_s_per_game_s'] or 0, r['cores'], r['screen_fps'] or 0,
                  r['frame_ms_median'] or 0, r['frame_ms_p95'] or 0, r['game_rate'] or 0, r['ws_gb'],
                  '%.1f' % r['sim_ms'] if r['sim_ms'] else '-', '%.2f' % r['gate_pre_ms'] if r['gate_pre_ms'] is not None else '-',
                  ' '.join('%s %.2f' % (g, v) for g, v in r['threads'].items() if v >= 0.05)))
        print('    threads: ' + ', '.join('%s %.2f' % kv for kv in r['by_desc'].items()))
        if args.timing and r['timing']:
            print('    ' + ' '.join('%s=%.0f' % kv for kv in sorted(r['timing'].items(), key=lambda kv: -kv[1])[:25]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)
    m = sub.add_parser('modded')
    m.add_argument('--dll', required=True)
    m.add_argument('--session', required=True, help='a folder of .local/perf/sessions (perf_stats.py overlay)')
    m.add_argument('--name', required=True)
    m.add_argument('--solo', type=int)
    m.add_argument('--set', action='append', default=[])
    m.add_argument('--lanes', default='C:/x4ls-lanes-perfstats')
    m.add_argument('--size', default='960x540')
    m.add_argument('--first-profile', type=int, default=4, help='X4LS_FIRST_PROFILE: 4 = x4-a+x4-b, 2 = x4-d (solo 1)')
    v = sub.add_parser('vanilla')
    v.add_argument('--save', required=True)
    v.add_argument('--name', required=True)
    v.add_argument('--profile', type=int, default=45857)
    v.add_argument('--minutes', type=float, default=3)
    v.add_argument('--settle', type=float, default=60)
    v.add_argument('--lanes', default='C:/x4ls-lanes-perfstats')
    v.add_argument('--size', default='960x540')
    r = sub.add_parser('report')
    r.add_argument('results', nargs='+')
    r.add_argument('--csv')
    r.add_argument('--timing', action='store_true')
    sub.add_parser("plan")
    o = sub.add_parser('overlay')
    o.add_argument('--dll', required=True)
    o.add_argument('--session-dir', required=True, help="a kit's ready-made session (session-save.xml.gz, session.json)")
    o.add_argument('--name', required=True)
    o.add_argument('--set', action='append', default=[])
    o.add_argument('--plan', choices=sorted(PLANS), default='full')
    args = p.parse_args()
    if args.cmd == 'modded':
        return run_modded(args)
    if args.cmd == 'vanilla':
        return run_vanilla(args)
    if args.cmd == 'overlay':
        return make_overlay(args)
    if args.cmd == 'report':
        return report(args)
    print(rc.lua(plan(2)))
    for w in windows():
        print(w)


if __name__ == '__main__':
    sys.exit(main())
