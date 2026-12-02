"""Runs on the second Windows test PC (the laptop) from this PC, over ssh: a release line pushed there (a git archive of
a commit, a gate DLL, a save), a solo or two-client `release_check.py perf` or `x4ls play` started in the laptop's
desktop session through a one-off scheduled task, waited for, and its run folders fetched back. The laptop is held by
C:/x4ls-locks/laptop (mkdir + owner.txt on this PC) for the run.

    python tools/dev/laptop_run.py state                                   power, clocks, memory, programs, user idle
    python tools/dev/laptop_run.py push --name rk22 --commit 7b4bb617 --dll DLL --save DIR
    python tools/dev/laptop_run.py doctor --name rk22                      x4ls doctor in the pushed tree
    python tools/dev/laptop_run.py perf --name rk22 --solo 1 --minutes 6   (no --solo: every client of the session)
    python tools/dev/laptop_run.py perf --name rk22 --solo 1 --plan still --presentmon PM.exe   (at rest, frames by PresentMon)
    python tools/dev/laptop_run.py vanilla --name rk22 --snapshot REMOTE_SAVE --profile 45854 --presentmon PM.exe
                                                                           plain X4 (no extension of ours, no gate) at rest
    python tools/dev/laptop_run.py play --name rk22 --clients 2 --overlay REMOTE --snapshot REMOTE [-- x4ls play args]
    python tools/dev/laptop_run.py stop --name rk22                        this tool's processes there (by path)
    python tools/dev/laptop_run.py summary DIR [DIR ...]                   the figures of fetched runs again

What it does there, and why:
- Everything lives under <root>\\<name> (default C:\\x4mp\\<name>): repo\\ (the archive, with a .laptop-run-tree marker
  holding the commit), dll\\, save\\, jobs\\<job>\\ (job.json, out.log, done, samples\\) and a copy of this tool, which
  is the driver of a job there (`remote`). A Python venv with psutil (<root>\\venv-bench) runs it: without psutil the
  release check samples no processor time and sees no other X4.
- OpenSSH lands in session 0, where X4 gets no desktop. A job starts as a one-off scheduled task in the user's session
  (interactive token, a trigger in the past so it never fires by itself, run once by schtasks /Run, deleted after).
  The task is registered from XML for three settings the /SC ONCE form cannot give: priority 4 (a normal process, as a
  run started from a shell on this PC; the default 7 is below normal with lower memory and I/O priority), no stop on
  battery and a time limit.
- release_check.py perf there runs without --locks (the laptop has no slots): its own profile guard allows only
  45855..45858 then; the driver passes the laptop's disposable profiles (--profiles, default 45850,45851) as the held
  ones, and always --keep-logs. Nothing else of the measurement changes.
- Nothing is deleted recursively, here or there (the user, 28 Nov): a tree is never replaced (push another commit
  under a fresh --name), raw logs stay in the run folders, the files a call sends go to a fresh local folder
  (.local/laptop-runs/staging). A run over --fetch-max-mb comes back without its raw logs (files up to 8 MB each).
- Samplers beside the run (samples\\): typeperf (processor performance and time; its memory counters where the
  laptop has them: on the 28 Nov laptop the Memory counter set is missing), nvidia-smi (clocks, load, power), psutil
  (available memory, the page file, each X4's working set, private bytes and page faults, the power line). The memory
  watchdog, a sampler of its own (available memory every second), stops the job's X4 when available memory stays below
  --memory-floor-gb for 3 s, or at once below half of it.
- Before a job: no X4 there that is not this tool's (by the lanes path); OneDrive stopped for the run and started
  again after; free memory >= --min-free-gb-per-x4 per X4; while C:/x4ls-locks/USER-PLAYING.txt exists the job waits
  until the laptop's user has been idle --idle-s seconds.
- Processes are stopped only by this job's tree or lanes path in their command line.
- Lanes: a perf or play job on the default lanes (C:\\x4ls-lanes-bench) that still hold game views (a stopped job's c1,
  c2, ...: x4ls refuses such lanes) takes the first of C:\\x4ls-lanes-bench-2, -3, ... without views and prints it.
  Lanes named with --lanes are used as given.
- Plain X4 against the mod (vanilla, 28 Nov): a new game view with the official DLCs only, a disposable profile never
  used there, the launcher's config and the same save, X4 started with a client's arguments (no extension, so no
  probe and no gate); the start menu's Continue by Enter sent as a window message; then --minutes at rest. Its game
  clock is read from X4's memory (TimerBase, X4 9.00), the frames by PresentMon (--presentmon: the official console
  build of GameTechDev/PresentMon, run over the elevated ssh session); `perf --plan still` is the mod's run of the same
  situation (the release check's flight plan left empty).
"""
import argparse
import base64
import csv
import hashlib
import io
import json
import os
import re
import secrets
import shutil
import statistics
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def _laptop_host():
    """The laptop's ssh target (user@host): $X4MP_LAPTOP_HOST, else the first line of ~/.x4mp/laptop_host.txt.

    Kept out of the repository on purpose (a private machine and account name)."""
    env = os.environ.get('X4MP_LAPTOP_HOST', '').strip()
    if env:
        return env
    try:
        return (Path.home() / '.x4mp' / 'laptop_host.txt').read_text(encoding='utf-8').splitlines()[0].strip()
    except (OSError, IndexError):
        return ''


HOST = _laptop_host()
REMOTE_ROOT = 'C:\\x4mp'
LOCKS = Path('C:/x4ls-locks')
LANES = 'C:\\x4ls-lanes-bench'
PROFILES = (45850, 45851)
MARKER = '.laptop-run-tree'
VENV = 'venv-bench'
TASK_PREFIX = 'x4mp-laptoprun-'
SSH_OPTS = ['-o', 'LogLevel=ERROR', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=20', '-o', 'ServerAliveInterval=30']
# release_check's launcher index of a profile id (profile.ALL_PROFILES order): X4LS_FIRST_PROFILE of client 1
ALL_PROFILES = (45850, 45851, 45853, 45854, 45855, 45856, 45857, 45858)
COUNTERS = ('\\Memory\\Available MBytes', '\\Memory\\Page Reads/sec', '\\Processor Information(_Total)\\% Processor Performance',
            '\\Processor Information(_Total)\\% Processor Time', '\\Processor Information(_Total)\\Processor Frequency')
GPU_QUERY = 'timestamp,name,pstate,clocks.gr,clocks.mem,power.draw,temperature.gpu,utilization.gpu,memory.used'
OVERLAYS = {'961cc777-2547-4f9d-8174-7d86181b8a7a': 'best power efficiency', '00000000-0000-0000-0000-000000000000': 'balanced',
            'ded574b5-45a0-4f42-8737-46345c09c238': 'best performance'}


def log(text):
    print(time.strftime('%H:%M:%S ') + text, flush=True)


STAGING = ROOT / '.local/laptop-runs/staging'


class fresh_folder:
    """A new local folder for the few files one call sends (job.json, a task's XML, a long script, the tree's tar).
    Never cleared: no recursive deletes on this PC or the laptop (the user, 28 Nov); a folder holds a few small files."""

    def __enter__(self):
        path = STAGING / ('%s-%s' % (time.strftime('%Y%m%d-%H%M%S'), secrets.token_hex(3)))
        path.mkdir(parents=True)
        return path

    def __exit__(self, *exc):
        return False


# ---------------------------------------------------------------------------------------------------------------------
# Pure parts (tests/test_laptop_run.py).
def win(*parts):
    """A Windows path of parts joined with backslashes (forward slashes in a part turned)."""
    out = []
    for i, part in enumerate(parts):
        part = str(part).replace('/', '\\')
        out.append(part.rstrip('\\') if i == 0 else part.strip('\\'))
    return '\\'.join(p for p in out if p)


def scp_path(path):
    """A remote Windows path as scp takes it (C:/x4mp/...)."""
    return str(path).replace('\\', '/')


def lanes_views(names):
    """The game views among a lanes folder's subfolders (x4ls names them c1, c2, ...)."""
    return sorted((n for n in names if re.fullmatch(r'c\d+', n)), key=lambda n: int(n[1:]))


def pick_lanes(default, listing, limit=99):
    """The default lanes folder there, or the first of default-2, default-3, ... that holds no game view (x4ls refuses
    lanes that still hold views, e.g. after a stopped job; this tool deletes nothing). listing(path) gives the names of
    the folder's subfolders ([] when it does not exist). Returns (path, [(skipped path, its views)])."""
    skipped = []
    for k in range(1, limit + 1):
        path = default if k == 1 else '%s-%d' % (default, k)
        views = lanes_views(listing(path))
        if not views:
            return path, skipped
        skipped.append((path, views))
    raise SystemExit('every lanes folder there from %s to %s-%d holds game views' % (default, default, limit))


def ps_literal(text):
    """A PowerShell single-quoted string literal."""
    return "'" + str(text).replace("'", "''") + "'"


def encoded(script):
    """powershell -EncodedCommand's argument: the script as base64 of UTF-16LE."""
    return base64.b64encode(script.encode('utf-16-le')).decode('ascii')


def profile_index(profile):
    """X4LS_FIRST_PROFILE (the launcher's index) of a disposable profile id."""
    if profile not in ALL_PROFILES:
        raise ValueError('%s is no disposable launcher profile (%s)' % (profile, ', '.join(map(str, ALL_PROFILES))))
    return ALL_PROFILES.index(profile)


def first_profile_for(profiles, solo=None):
    """X4LS_FIRST_PROFILE so that client 1 (or client `solo` of a --solo run) takes profiles[0], and a pair takes
    profiles[0] and the next id of the launcher's list, which must be profiles[1]."""
    index = profile_index(profiles[0])
    if solo:
        return (index - (solo - 1)) % len(ALL_PROFILES)
    if len(profiles) > 1 and ALL_PROFILES[(index + 1) % len(ALL_PROFILES)] != profiles[1]:
        raise ValueError('profiles %s are not neighbours in the launcher list %s' % (profiles, ALL_PROFILES))
    return index


def task_xml(command, arguments, user, description, hours=6, priority=4):
    """A one-off scheduled task in the user's desktop session: interactive token (it runs only while the user is logged
    on, in that session), a time trigger in the past (never fires by itself: schtasks /Run starts it), priority 4 (a
    normal process), no stop on battery, a time limit."""
    def x(text):
        return str(text).replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;')
    return ('<?xml version="1.0" encoding="UTF-16"?>\n'
            '<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">\n'
            '  <RegistrationInfo><Description>%s</Description></RegistrationInfo>\n'
            '  <Triggers><TimeTrigger><StartBoundary>2020-01-01T00:00:00</StartBoundary><Enabled>true</Enabled></TimeTrigger></Triggers>\n'
            '  <Principals><Principal id="Author"><UserId>%s</UserId><LogonType>InteractiveToken</LogonType>'
            '<RunLevel>LeastPrivilege</RunLevel></Principal></Principals>\n'
            '  <Settings>\n'
            '    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\n'
            '    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\n'
            '    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\n'
            '    <AllowHardTerminate>true</AllowHardTerminate>\n'
            '    <StartWhenAvailable>false</StartWhenAvailable>\n'
            '    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\n'
            '    <IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>\n'
            '    <AllowStartOnDemand>true</AllowStartOnDemand>\n'
            '    <Enabled>true</Enabled>\n'
            '    <Hidden>false</Hidden>\n'
            '    <RunOnlyIfIdle>false</RunOnlyIfIdle>\n'
            '    <WakeToRun>false</WakeToRun>\n'
            '    <ExecutionTimeLimit>PT%dH</ExecutionTimeLimit>\n'
            '    <Priority>%d</Priority>\n'
            '  </Settings>\n'
            '  <Actions Context="Author"><Exec><Command>%s</Command><Arguments>%s</Arguments></Exec></Actions>\n'
            '</Task>\n') % (x(description), x(user), hours, priority, x(command), x(arguments))


def cmd_arg(text):
    """One argument of a Windows command line (CommandLineToArgvW rules: quotes where needed, backslashes before a
    quote doubled)."""
    text = str(text)
    if text and not re.search(r'[\s"]', text):
        return text
    out, slashes = '"', 0
    for ch in text:
        if ch == '\\':
            slashes += 1
            continue
        if ch == '"':
            out += '\\' * (slashes * 2 + 1) + '"'
        else:
            out += '\\' * slashes + ch
        slashes = 0
    return out + '\\' * (slashes * 2) + '"'


def driver_command(python, tool, job_dir, title):
    """(command, arguments) of the task: cmd starts the driver minimized in a console of its own (its children, the
    launcher's powershell and taskkill, share that console instead of each opening a window) and returns."""
    inner = ' '.join(cmd_arg(a) for a in (python, '-u', tool, 'remote', '--job', job_dir))
    return 'C:\\Windows\\System32\\cmd.exe', '/c start %s /min %s' % (cmd_arg(title), inner)


def pick_save(names):
    """The save of a save folder: its one *.xml.gz (a folder with several must name it)."""
    saves = sorted(n for n in names if n.endswith('.xml.gz') and '/' not in n.replace('\\', '/'))
    if len(saves) != 1:
        raise SystemExit('the save folder holds %s: name the save with --save-file' % (', '.join(saves) or 'no *.xml.gz'))
    return saves[0]


def perf_argv(base, dll, save_file, minutes, first_profile, lanes, display, solo=None, tag='', keep_logs=False, size=None,
              session='session.json', recipe='overlay', extra=()):
    """release_check.py perf's arguments for a pushed release line (base: <root>\\<name>)."""
    argv = ['perf', '--candidate', dll, '--save', win(base, 'save', save_file)]
    if session:
        argv += ['--session', win(base, 'save', session)]
    if recipe:
        argv += ['--recipe', win(base, 'save', recipe)]
    argv += ['--minutes', ('%g' % minutes), '--repeat', '1', '--first-profile', str(first_profile), '--lanes', lanes,
             '--display', str(display)]
    if size:
        argv += ['--size', size]
    if solo:
        argv += ['--solo', str(solo)]
    if tag:
        argv.append('--tag=' + tag)          # a tag may start with '-' (argparse would take it for an option)
    if keep_logs:
        argv.append('--keep-logs')
    return argv + list(extra)


def play_argv(overlay, snapshot, lanes, display, solo=None, clients=None, size='960x540', extra=()):
    """x4ls play's arguments (unattended: closes when the session is over, never takes the focus)."""
    argv = ['play', '--overlay', overlay, '--snapshot', snapshot, '--close-when-over', '--never-focus', '--size', size,
            '--lanes', lanes]
    if display:
        argv += ['--display', str(display)]
    argv += ['--solo', str(solo)] if solo else ['--clients', str(clients or 2)]
    return argv + list(extra)


SMALL_MB = 8


def file_listing(text):
    """{relative path with forward slashes: bytes} of 'LENGTH|RELATIVE PATH' lines."""
    out = {}
    for line in text.splitlines():
        size, sep, rel = line.strip().partition('|')
        if sep and size.isdigit() and rel:
            out[rel.replace('\\', '/')] = int(size)
    return out


def small_files(files, limit_mb):
    """The files of a listing up to limit_mb each, in order."""
    return [rel for rel, size in sorted(files.items()) if size <= limit_mb * 2 ** 20]


RUN_DIR = re.compile(r'([A-Za-z]:\\[^\s"\']*?\\\.local\\runs\\\d{8}-\d{6})')


def run_dirs(text):
    """The run folders a job's output names (release_check: 'run C:\\...\\.local\\runs\\<time> (490 s)'), in order, once."""
    out = []
    for m in RUN_DIR.finditer(text):
        if m.group(1) not in out:
            out.append(m.group(1))
    return out


def primary_display(monitors):
    """The number Windows gives the primary monitor (its device name \\\\.\\DISPLAY<n>), 0 when unknown."""
    for m in monitors or []:
        if m.get('primary'):
            found = re.search(r'DISPLAY(\d+)$', m.get('device') or '')
            return int(found.group(1)) if found else 0
    return 0


def foreign_x4(processes, mine):
    """The X4 processes whose command line names none of `mine` (this job's lanes or tree): a person's game or another
    agent's run."""
    marks = [str(m).replace('/', '\\').lower() for m in mine]
    return [p for p in processes or [] if not any(m in (p.get('cmd') or '').replace('/', '\\').lower() for m in marks)]


def memory_need(free_gb, clients, per_x4):
    """'' when free_gb covers clients x per_x4, else why not."""
    need = clients * per_x4
    return '' if free_gb >= need else 'free memory %.1f GB, %d X4 need %.0f (--min-free-gb-per-x4 %g)' % (free_gb, clients, need, per_x4)


def overlay_name(guid):
    return OVERLAYS.get((guid or '').lower(), guid or 'unknown')


def numbers(values):
    out = []
    for v in values:
        try:
            out.append(float(v))
        except (TypeError, ValueError):
            pass
    return out


def stats(values):
    vals = numbers(values)
    if not vals:
        return None
    return {'n': len(vals), 'mean': statistics.fmean(vals), 'min': min(vals), 'max': max(vals)}


def counters_summary(text):
    """{counter name: stats} of a typeperf CSV (the first column the time; a counter's name the last part of its path)."""
    rows = list(csv.reader(io.StringIO(text)))
    if not rows:
        return {}
    head = rows[0]
    out = {}
    for i, name in enumerate(head[1:], 1):
        short = name.split('\\')[-1] if '\\' in name else name
        s = stats(r[i].strip() for r in rows[1:] if len(r) > i and r[i].strip())
        if s:
            out[short] = s
    return out


def gpu_summary(text):
    """{field: stats} of nvidia-smi --format=csv,noheader rows of GPU_QUERY (units stripped), plus the GPU's name."""
    fields = GPU_QUERY.split(',')
    cols = {f: [] for f in fields}
    for row in csv.reader(io.StringIO(text)):
        if len(row) != len(fields) or row[0].strip().startswith('timestamp'):
            continue
        for f, v in zip(fields, row):
            cols[f].append(re.sub(r'\s*(MHz|MiB|W|%)$', '', v.strip()))
    out = {f: stats(cols[f]) for f in ('clocks.gr', 'clocks.mem', 'power.draw', 'temperature.gpu', 'utilization.gpu', 'memory.used')}
    out = {k: v for k, v in out.items() if v}
    if cols['name']:
        out['name'] = cols['name'][0]
        states = sorted(set(cols['pstate']))
        out['pstate'] = ','.join(states)
    return out


def memory_summary(lines):
    """From the psutil sampler's rows: the least available memory, how far the page file's use rose over the job, each
    X4's largest working set and private bytes (GB), and whether the power line was ever off."""
    least, peak, plugged, pagefile = None, {}, set(), []
    for line in lines:
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if row.get('avail_gb') is not None:
            least = row['avail_gb'] if least is None else min(least, row['avail_gb'])
        if row.get('pagefile_gb') is not None:
            pagefile.append(row['pagefile_gb'])
        if row.get('plugged') is not None:
            plugged.add(bool(row['plugged']))
        for pid, p in (row.get('x4') or {}).items():
            have = peak.setdefault(pid, {'rss_gb': 0.0, 'private_gb': 0.0})
            have['rss_gb'] = max(have['rss_gb'], p.get('rss_gb') or 0)
            have['private_gb'] = max(have['private_gb'], p.get('private_gb') or 0)
    return {'least_avail_gb': least, 'x4': peak, 'on_battery': (False in plugged) if plugged else None,
            'pagefile_rise_gb': round(max(pagefile) - pagefile[0], 2) if pagefile else None}


def game_rate(pairs):
    """X4's game seconds per wall second: the least-squares slope of (wall time, log stamp) pairs; None with fewer than
    two distinct stamps."""
    pts = [(t, g) for t, g in pairs if g is not None]
    if len({g for _, g in pts}) < 2:
        return None
    mt, mg = statistics.fmean(t for t, _ in pts), statistics.fmean(g for _, g in pts)
    den = sum((t - mt) ** 2 for t, _ in pts)
    return sum((t - mt) * (g - mg) for t, g in pts) / den if den else None


def percentile(values, p):
    vals = sorted(values)
    return vals[min(len(vals) - 1, max(0, int(round(p / 100.0 * (len(vals) - 1)))))] if vals else None


def presentmon_summary(text, start_ms=None, end_ms=None, app='x4.exe'):
    """One application's frames in a PresentMon 2 CSV (--qpc_time_ms --v2_metrics) between two counter times (ms): frames,
    frames per second over the span, FrameTime (the time between presents) mean and percentiles, CPUBusy and GPUBusy
    means, frames displayed. {} without frames."""
    rows = list(csv.DictReader(io.StringIO(text.lstrip(chr(0xfeff)))))     # PresentMon writes a byte order mark
    rows = [r for r in rows if (r.get('Application') or '').lower() == app and numbers([r.get('CPUStartQPCTime')])]
    rows = [r for r in rows if (start_ms is None or float(r['CPUStartQPCTime']) >= start_ms) and
            (end_ms is None or float(r['CPUStartQPCTime']) <= end_ms)]
    if len(rows) < 2:
        return {}
    times = [float(r['CPUStartQPCTime']) for r in rows]
    span = (max(times) - min(times)) / 1000.0
    frame = numbers(r.get('FrameTime') for r in rows)
    return {'frames': len(rows), 'span_s': span, 'fps': (len(rows) - 1) / span if span else None,
            'frametime_ms': {'mean': statistics.fmean(frame), 'p50': percentile(frame, 50), 'p90': percentile(frame, 90),
                             'p99': percentile(frame, 99)} if frame else None,
            'cpubusy_ms': statistics.fmean(numbers(r.get('CPUBusy') for r in rows) or [0]),
            'gpubusy_ms': statistics.fmean(numbers(r.get('GPUBusy') for r in rows) or [0]),
            'displayed': len(numbers(r.get('DisplayedTime') for r in rows)), 'pids': sorted({r.get('ProcessID') for r in rows})}


def relay_window(text, skip=600):
    """(first time, last time, first tick, last tick) of the relay's released permits from tick `skip` (native-inputs.jsonl
    released_at: the relay's time.perf_counter, seconds); None without two."""
    first = last = None
    for m in re.finditer(r'\{"tick":(\d+),"released_at":([\d.]+)', text):
        tick, at = int(m.group(1)), float(m.group(2))
        if tick < skip:
            continue
        first = first or (at, tick)
        last = (at, tick)
    if not first or last[1] <= first[1]:
        return None
    return first[0], last[0], first[1], last[1]


def clock_rates(lines, t0=None, t1=None):
    """{X4 pid: game seconds per wall second} from the sampler's rows (game clock read from X4) between two wall times."""
    pairs = {}
    for line in lines:
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if (t0 is not None and row.get('t', 0) < t0) or (t1 is not None and row.get('t', 0) > t1):
            continue
        for pid, p in (row.get('x4') or {}).items():
            if p.get('game') is not None:
                pairs.setdefault(pid, []).append((row['t'], p['game']))
    return {pid: r for pid, r in ((pid, game_rate(v)) for pid, v in pairs.items()) if r is not None}


def thread_breakdown(lines, t0=None, t1=None):
    """{pid: {'span_s', 'total_s', 'groups': [{'start', 'desc', 'threads', 'cpu_s', 'max_s'}]}} from threads.jsonl rows:
    each thread's processor seconds between the first row at or after t0 and the last at or before t1 of its process
    (a thread born in between counts from 0), grouped by start address and description, the largest first."""
    facts, rows = {}, {}
    for line in lines:
        try:
            row = json.loads(line)
        except ValueError:
            continue
        for tid, f in (row.get('new') or {}).items():
            facts[(row['pid'], tid)] = (f[0] or '?', f[1] or '')
        if (t0 is None or row['t'] >= t0) and (t1 is None or row['t'] <= t1):
            rows.setdefault(row['pid'], []).append(row)
    out = {}
    for pid, rs in rows.items():
        if len(rs) < 2:
            continue
        first, last = rs[0], rs[-1]
        groups, single = {}, []
        for tid, cpu in last['cpu'].items():
            used = cpu - first['cpu'].get(tid, 0.0)
            start, desc = facts.get((pid, tid), ('?', ''))
            single.append({'tid': tid, 'start': start, 'desc': desc, 'cpu_s': used})
            key = (start, re.sub(r'\s*#?\d+$', '', desc))      # 'JobThread #07' with the other JobThreads
            g = groups.setdefault(key, {'start': key[0], 'desc': key[1], 'threads': 0, 'cpu_s': 0.0, 'max_s': 0.0})
            g['threads'] += 1
            g['cpu_s'] += used
            g['max_s'] = max(g['max_s'], used)
        span = last['t'] - first['t']
        out[pid] = {'span_s': span, 'total_s': sum(g['cpu_s'] for g in groups.values()),
                    'groups': sorted(groups.values(), key=lambda g: -g['cpu_s']), 'threads': sorted(single, key=lambda t: -t['cpu_s'])}
    return out


def thread_lines(name, breakdown, top=8):
    out = []
    for pid, b in sorted(breakdown.items()):
        span = b['span_s'] or 1
        out.append('%-28s X4 pid %s: %.2f cores over %.0f s; by start address: %s' % (
            name, pid, b['total_s'] / span, span, '; '.join(
                '%s%s x%d %.2f cores (one at most %.2f)' % (g['start'], ' "%s"' % g['desc'] if g['desc'] else '', g['threads'],
                                                          g['cpu_s'] / span, g['max_s'] / span) for g in b['groups'][:top])))
        out.append('%-28s the busiest threads: %s' % ('', '; '.join(
            'tid %s %s%s %.2f cores' % (t['tid'], t['start'], ' "%s"' % t['desc'] if t['desc'] else '', t['cpu_s'] / span)
            for t in b.get('threads', [])[:top])))
    return out


def to_qpc(t, clock):
    """A time.time() value of the laptop on the performance counter in ms (clock: clock_pair() of the same run)."""
    return clock['qpc_ms'] + (t - clock['time']) * 1000.0


def from_qpc(q_ms, clock):
    """A performance counter time (ms) as the laptop's time.time() (clock: clock_pair() of the same run)."""
    return clock['time'] + (q_ms - clock['qpc_ms']) / 1000.0


FIGURES = (('tps', 'ticks/s', '%.1f', 1), ('tick_us', 'per tick ms', '%.1f', 1e-3), ('cpu_us', 'cpu/tick ms', '%.1f', 1e-3),
           ('frames_per_tick', 'frames/tick', '%.2f', 1), ('shown_us', 'shown ms', '%.1f', 1e-3), ('frame_us', 'rframe ms', '%.2f', 1e-3))


def shown_frames(p):
    """A profile with its frames per tick and shown frame time where a release check from before c0421d5f left them out:
    a RENDER_DISPLAY render_frames counter that never rose is the step's own frame only (1 per tick)."""
    if p.get('frames_per_tick') is None and 'RENDER_DISPLAY.render_frames' in (p.get('timing') or {}) \
            and 'RENDER_DISPLAY.render_frames' not in (p.get('rates') or {}):
        p = dict(p, frames_per_tick=1.0, shown_us=(1e6 / p['tps']) if p.get('tps') else None)
    return p


def profile_rows(profile):
    """[(client, {figure: text})] of a release-check-profile.json."""
    out = []
    for k in sorted(profile, key=lambda s: int(s)):
        p = shown_frames(profile[k])
        row = {}
        for key, _, form, scale in FIGURES:
            v = p.get(key)
            row[key] = (form % (v * scale)) if isinstance(v, (int, float)) else '-'
        row['ticks'] = '%s..%s' % tuple(p['ticks']) if p.get('ticks') else '-'
        row['other_x4'] = str(p.get('other_x4')) if p.get('other_x4') is not None else '-'
        out.append((int(k), row))
    return out


def profile_table(name, profile):
    lines = []
    for k, row in profile_rows(profile):
        lines.append('%-28s client %d: %s, ticks %s, other X4 %s' % (name, k, ', '.join('%s %s' % (label, row[key]) for key, label, _, _ in FIGURES),
                                                                   row['ticks'], row['other_x4']))
    return lines


class Lock:
    """C:/x4ls-locks/laptop on this PC: one user of the laptop at a time (mkdir + owner.txt, removed after). A lock whose
    owner.txt starts with this runner's name is its own (taken by hand or by an outer run): used, and left in place."""

    def __init__(self, name, what, root=LOCKS, poll=30, say=log):
        self.name, self.what, self.dir, self.poll, self.say = name, what, Path(root) / 'laptop', poll, say
        self.took = False

    def owner(self):
        try:
            return (self.dir / 'owner.txt').read_text(encoding='utf-8', errors='replace').strip()
        except OSError:
            return None

    def try_take(self):
        try:
            self.dir.mkdir(parents=False)
        except FileExistsError:
            owner = self.owner() or ''
            return owner.startswith(self.name + ' ') or owner == self.name, owner
        (self.dir / 'owner.txt').write_text('%s (%s) %s\n' % (self.name, self.what, time.strftime('%Y-%m-%d %H:%M:%S')), encoding='utf-8')
        self.took = True
        return True, ''

    def acquire(self, deadline=None):
        said = None
        while True:
            ok, owner = self.try_take()
            if ok:
                self.say('lock %s: %s' % (self.dir, 'taken' if self.took else 'already ours'))
                return self
            if owner != said:
                self.say('lock %s held by: %s (waiting)' % (self.dir, owner))
                said = owner
            if deadline and time.time() > deadline:
                raise TimeoutError('the laptop is held: %s' % owner)
            time.sleep(self.poll)

    def release(self):
        if not self.took:
            return
        try:
            (self.dir / 'owner.txt').unlink()
        except OSError:
            pass
        try:
            self.dir.rmdir()
        except OSError:
            pass
        self.took = False

    def __enter__(self):
        return self.acquire()

    def __exit__(self, *exc):
        self.release()
        return False


# ---------------------------------------------------------------------------------------------------------------------
# ssh and scp.
class Remote:
    def __init__(self, host=HOST, root=REMOTE_ROOT):
        if not host:
            raise SystemExit('laptop_run: no laptop host: set X4MP_LAPTOP_HOST=user@host or write it into '
                             '~/.x4mp/laptop_host.txt')
        self.host, self.root = host, root

    def ssh(self, command, timeout=600, check=True):
        p = subprocess.run(['ssh', *SSH_OPTS, self.host, command], capture_output=True, timeout=timeout)
        out = p.stdout.decode('utf-8', 'replace')
        if check and p.returncode:
            raise RuntimeError('ssh %s: exit %d: %s%s' % (command[:80], p.returncode, out[-800:], p.stderr.decode('utf-8', 'replace')[-800:]))
        return out

    def ps(self, script, timeout=600, check=True):
        """A PowerShell script there; its output. A long script goes as a file (cmd's 8191-character line)."""
        script = "$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'\n" + script
        if len(encoded(script)) < 7000:
            return self.ssh('powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand ' + encoded(script), timeout, check)
        with fresh_folder() as tmp:
            local = Path(tmp) / ('lr-%s.ps1' % secrets.token_hex(4))
            local.write_text(script, encoding='utf-8-sig')
            remote = win(self.root, local.name)
            self.put(local, remote)
        try:
            return self.ssh('powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File ' + remote, timeout, check)
        finally:
            self.ssh('del /q ' + remote, check=False)

    def ps_json(self, script, timeout=600):
        out = self.ps(script, timeout).strip()
        return json.loads(out[out.find('{'):] if '{' in out else out or 'null')

    def put(self, local, remote, recursive=False):
        cmd = ['scp', *SSH_OPTS, '-q'] + (['-r'] if recursive else []) + [str(local), '%s:%s' % (self.host, scp_path(remote))]
        subprocess.run(cmd, check=True, timeout=3600)

    def get(self, remote, local, recursive=False):
        Path(local).parent.mkdir(parents=True, exist_ok=True)
        cmd = ['scp', *SSH_OPTS, '-q'] + (['-r'] if recursive else []) + ['%s:%s' % (self.host, scp_path(remote)), str(local)]
        subprocess.run(cmd, check=True, timeout=3600)

    def mkdir(self, path):
        self.ps('New-Item -ItemType Directory -Force -Path %s | Out-Null' % ps_literal(path))

    def hashes(self, folder):
        """{relative path with forward slashes: sha256} of every file under a remote folder ({} when it is missing)."""
        out = self.ps('$f = %s; if (Test-Path $f) { $n = (Resolve-Path $f).Path.Length + 1; $h = @{}; '
                      'Get-ChildItem -LiteralPath $f -Recurse -File | ForEach-Object { $h[$_.FullName.Substring($n).Replace([char]92, [char]47)] = '
                      '(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLower() }; $h | ConvertTo-Json -Compress } else { "{}" }'
                      % ps_literal(folder)).strip()
        return json.loads(out or '{}') if out.startswith('{') else {}


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def local_hashes(folder):
    folder = Path(folder)
    return {p.relative_to(folder).as_posix(): sha256(p) for p in sorted(folder.rglob('*')) if p.is_file()}


def push_plan(local, remote):
    """The relative paths whose remote copy is missing or differs."""
    return [rel for rel, h in sorted(local.items()) if remote.get(rel) != h]


# ---------------------------------------------------------------------------------------------------------------------
# The laptop's state.
FACTS_PS = r'''
$os = Get-CimInstance Win32_OperatingSystem
Add-Type -AssemblyName System.Windows.Forms
$p = [System.Windows.Forms.SystemInformation]::PowerStatus
$o = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes' -ErrorAction SilentlyContinue
$x4 = @(Get-CimInstance Win32_Process -Filter "Name='X4.exe'" | ForEach-Object { @{pid = $_.ProcessId; cmd = $_.CommandLine} })
$od = @(Get-CimInstance Win32_Process -Filter "Name='OneDrive.exe'" | ForEach-Object { @{pid = $_.ProcessId; exe = $_.ExecutablePath} })
$user = (Get-CimInstance Win32_ComputerSystem).UserName
@{free_gb = [math]::Round($os.FreePhysicalMemory / 1MB, 2); total_gb = [math]::Round($os.TotalVisibleMemorySize / 1MB, 2);
  power_line = "$($p.PowerLineStatus)"; battery_pct = [int]($p.BatteryLifePercent * 100);
  plan = ((powercfg /getactivescheme) | Out-String).Trim(); overlay_ac = "$($o.ActiveOverlayAcPowerScheme)"; overlay_dc = "$($o.ActiveOverlayDcPowerScheme)";
  x4 = $x4; onedrive = $od; user = $user; whoami = (whoami)} | ConvertTo-Json -Compress -Depth 4
'''

STATE_PS = r'''
$ErrorActionPreference = 'SilentlyContinue'
"time      " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
$cs = Get-CimInstance Win32_ComputerSystem
"machine   " + $cs.Manufacturer + ' / ' + $cs.Model
Add-Type -AssemblyName System.Windows.Forms
$ps = [System.Windows.Forms.SystemInformation]::PowerStatus
"power     line " + $ps.PowerLineStatus + ", battery " + [int]($ps.BatteryLifePercent * 100) + "%"
"plan      " + ((powercfg /getactivescheme) | Out-String).Trim()
$o = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes'
"mode      AC " + $o.ActiveOverlayAcPowerScheme + ", DC " + $o.ActiveOverlayDcPowerScheme
$os = Get-CimInstance Win32_OperatingSystem
"memory    {0:N1} GB, free {1:N1} GB, commit {2:N1} of {3:N1} GB" -f ($os.TotalVisibleMemorySize/1MB), ($os.FreePhysicalMemory/1MB), (($os.TotalVirtualMemorySize-$os.FreeVirtualMemory)/1MB), ($os.TotalVirtualMemorySize/1MB)
$c = Get-CimInstance Win32_Processor
"cpu       " + $c.Name.Trim() + ", " + $c.NumberOfCores + " cores / " + $c.NumberOfLogicalProcessors + " threads, base " + $c.MaxClockSpeed + " MHz"
$pc = Get-Counter '\Processor Information(_Total)\% Processor Performance', '\Processor Information(_Total)\% Processor Time' -SampleInterval 2 -MaxSamples 1
$perf = ($pc.CounterSamples | Where-Object Path -like '*performance').CookedValue
$busy = ($pc.CounterSamples | Where-Object Path -like '*processor time').CookedValue
"cpu now   {0:N0}% of base = {1:N0} MHz effective, {2:N1}% busy" -f $perf, ($perf * $c.MaxClockSpeed / 100), $busy
$smi = Get-Command nvidia-smi -ErrorAction SilentlyContinue
if ($smi) { "gpu now   " + ((& nvidia-smi --query-gpu=name,driver_version,pstate,clocks.gr,clocks.max.gr,power.draw,temperature.gpu,utilization.gpu --format=csv,noheader) | Out-String).Trim() }
Get-CimInstance Win32_VideoController | ForEach-Object { "adapter   " + $_.Name + $(if ($_.CurrentHorizontalResolution) { " drives the screen " + $_.CurrentHorizontalResolution + "x" + $_.CurrentVerticalResolution + " @" + $_.CurrentRefreshRate + " Hz" } else { "" }) }
$gp = Get-ItemProperty 'HKCU:\Software\Microsoft\DirectX\UserGpuPreferences'
if ($gp) { $gp.PSObject.Properties | Where-Object { $_.Name -match 'X4' } | ForEach-Object { "gpu pref  " + $_.Name + " = " + $_.Value } }
"disk C    {0:N0} GB free" -f ((Get-PSDrive C).Free / 1GB)
foreach ($d in @("$env:LOCALAPPDATA\NVIDIA\DXCache", "$env:LOCALAPPDATA\NVIDIA\GLCache", "$env:LOCALAPPDATA\AMD\VkCache")) {
  if (Test-Path $d) { $fs = Get-ChildItem $d -Recurse -File; "cache     {0}: {1} files, {2:N0} MB, newest {3}" -f $d, $fs.Count, (($fs | Measure-Object Length -Sum).Sum / 1MB), (($fs | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime) } }
$docs = [Environment]::GetFolderPath('MyDocuments')
"documents " + $docs
Get-ChildItem (Join-Path $docs 'Egosoft\X4') -Directory | Where-Object { $_.Name -match '^458[45]\d$' } | ForEach-Object { "profile   " + $_.Name + " last written " + $_.LastWriteTime }
"programs (X4, Steam, OneDrive, Python and the busiest):"
Get-CimInstance Win32_Process | Where-Object { $_.Name -match '^(X4|steam|OneDrive|python|pythonw|ffmpeg|obs64)\.exe$' } | ForEach-Object { "  {0,-16} pid {1,-6} {2,6} MB  {3}" -f $_.Name, $_.ProcessId, [int]($_.WorkingSetSize/1MB), (($_.CommandLine + '') -replace '\s+', ' ').Substring(0, [Math]::Min(110, ($_.CommandLine + '').Length)) }
$a = Get-Process | Select-Object Id, ProcessName, CPU
Start-Sleep -Seconds 3
$b = Get-Process | Select-Object Id, ProcessName, CPU, WorkingSet64
$b | ForEach-Object { $q = $_; $r = $a | Where-Object Id -eq $q.Id; if ($r -and $q.CPU -ne $null) { [pscustomobject]@{N = $q.ProcessName; C = [math]::Round(($q.CPU - $r.CPU) / 3 * 100, 0); M = [int]($q.WorkingSet64 / 1MB)} } } | Sort-Object C -Descending | Select-Object -First 6 | ForEach-Object { "  {0,-30} {1,4}% of a core {2,6} MB" -f $_.N, $_.C, $_.M }
"largest memory:"
$b | Sort-Object WorkingSet64 -Descending | Select-Object -First 6 | ForEach-Object { "  {0,-30} {1,6} MB" -f $_.ProcessName, [int]($_.WorkingSet64 / 1MB) }
'''


def session_probe(args):
    """(On the laptop, in the user's session, by pythonw: no window.) The user's idle time, the monitors, the window in
    front, into a JSON file."""
    import ctypes
    from ctypes import wintypes
    user32, kernel32 = ctypes.windll.user32, ctypes.windll.kernel32

    class LastInput(ctypes.Structure):
        _fields_ = [('size', wintypes.UINT), ('time', wintypes.DWORD)]

    class Info(ctypes.Structure):
        _fields_ = [('size', wintypes.DWORD), ('monitor', wintypes.RECT), ('work', wintypes.RECT), ('flags', wintypes.DWORD),
                    ('device', wintypes.WCHAR * 32)]
    li = LastInput(ctypes.sizeof(LastInput), 0)
    user32.GetLastInputInfo(ctypes.byref(li))
    idle = ((kernel32.GetTickCount() - li.time) & 0xffffffff) / 1000.0
    monitors = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HANDLE, wintypes.HDC, ctypes.POINTER(wintypes.RECT), wintypes.LPARAM)
    def visit(monitor, _dc, _rect, _data):
        info = Info()
        info.size = ctypes.sizeof(Info)
        if user32.GetMonitorInfoW(wintypes.HANDLE(monitor), ctypes.byref(info)):
            r = info.monitor
            monitors.append({'device': info.device, 'rect': [r.left, r.top, r.right, r.bottom], 'primary': bool(info.flags & 1)})
        return True
    user32.EnumDisplayMonitors(None, None, visit, 0)
    title = ctypes.create_unicode_buffer(256)
    user32.GetWindowTextW(user32.GetForegroundWindow(), title, 256)
    Path(args.out).write_text(json.dumps({'idle_s': idle, 'monitors': monitors, 'front': title.value,
                                          'session': os.environ.get('SESSIONNAME')}), encoding='utf-8')
    return 0


# ---------------------------------------------------------------------------------------------------------------------
# The driver of a job on the laptop (`remote`): samplers, then release_check or x4ls, then the done file.
def allow_profiles(rc, profiles):
    """release_check without --locks allows only 45855..45858 (this PC's slots); on the laptop its disposable profiles
    are the held ones."""
    original = rc.play_once

    def play_once(repo, overlay, snapshot, lane, name, first_profile, clients=None, solo=None, log=print, timeout=None,
                  allowed=None, until=None):
        return original(repo, overlay, snapshot, lane, name, first_profile, clients, solo, log, timeout,
                        allowed or set(profiles), until)
    rc.play_once = play_once


def watchdog_due(history, floor_gb, samples=3):
    """True when the last `samples` values of available memory (GB) all lie below the floor, or the last one lies below
    half of it (memory that falls that fast does not wait for the count)."""
    tail = list(history)[-samples:]
    if not floor_gb or not tail:
        return False
    if tail[-1] is not None and tail[-1] < floor_gb / 2:
        return True
    return len(tail) >= samples and all(v is not None and v < floor_gb for v in tail)


def marks_match(cmd, marks):
    """A command line (lowercase, backslashes) names one of the job's marks as a folder: C:\\x4ls-lanes-bench matches
    C:\\x4ls-lanes-bench\\c1\\X4.exe, not C:\\x4ls-lanes-bench-2\\c1\\X4.exe (another job's lanes)."""
    return any(m and ((m.rstrip('\\') + '\\') in cmd or cmd.endswith(m.rstrip('\\'))) for m in marks)


class Samplers:
    """typeperf, nvidia-smi and psutil rows beside a job, and the memory watchdog: its own thread reads available memory
    every guard_every seconds, and with it below floor_gb for three readings in a row (or once below half of it) the job's
    X4 (by the lanes path in their command line) are stopped, so a run never pages the laptop to a halt. (28/29 Nov: the
    watchdog read the 5 s memory rows, three in a row, and a crisis run with 0.81 GB available for about 10 s passed it.)"""

    def __init__(self, folder, every=5, floor_gb=0.0, marks=(), thread_every=20, guard_every=1.0, available=None, killer=None):
        self.folder, self.every, self.floor_gb, self.thread_every = Path(folder), every, floor_gb, thread_every
        self.marks = [str(m).replace('/', '\\').lower() for m in marks if m]
        self.folder.mkdir(parents=True, exist_ok=True)
        self.procs, self.stop_flag, self.thread, self.fired = [], threading.Event(), None, None
        self.guard_every, self.available, self.killer, self.guard_thread = guard_every, available, killer, None

    def start(self):
        flags = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
        try:
            self.procs.append(subprocess.Popen(['typeperf', *COUNTERS, '-si', str(self.every), '-f', 'CSV', '-o',
                                                str(self.folder / 'counters.csv'), '-y'], stdout=subprocess.DEVNULL,
                                               stderr=subprocess.DEVNULL, creationflags=flags))
        except OSError:
            pass
        smi = shutil.which('nvidia-smi')
        if smi:
            self.procs.append(subprocess.Popen([smi, '--query-gpu=' + GPU_QUERY, '--format=csv,noheader', '-l', str(self.every),
                                                '-f', str(self.folder / 'gpu.csv')], stdout=subprocess.DEVNULL,
                                               stderr=subprocess.DEVNULL, creationflags=flags))
        self.thread = threading.Thread(target=self.memory, daemon=True)
        self.thread.start()
        self.start_guard()
        return self

    def start_guard(self):
        if self.floor_gb and self.marks:
            self.guard_thread = threading.Thread(target=self.guard, daemon=True)
            self.guard_thread.start()
        return self

    def guard(self):
        """The watchdog: available memory every guard_every seconds; fires once."""
        available = self.available
        if available is None:
            try:
                import psutil
            except ImportError:
                return
            available = lambda: psutil.virtual_memory().available / 2 ** 30
        history = []
        while not self.stop_flag.is_set() and self.fired is None:
            try:
                history.append(available())
            except Exception:                   # a failed reading counts as none (never as low)
                history.append(None)
            del history[:-8]
            if watchdog_due(history, self.floor_gb):
                self.fired = 'available memory %.2f GB, below %g GB (readings every %g s: %s)' % (
                    history[-1], self.floor_gb, self.guard_every, ', '.join('%.2f' % v for v in history[-3:] if v is not None))
                print(time.strftime('%H:%M:%S ') + "memory watchdog: %s: the job's X4 are stopped" % self.fired, flush=True)
                (self.killer or self.kill_x4)()
                return
            self.stop_flag.wait(self.guard_every)

    def memory(self):
        try:
            import psutil
        except ImportError:
            return
        history, clocks, next_threads, known = [], {}, {}, {}
        with open(self.folder / 'memory.jsonl', 'a', encoding='utf-8') as out, \
                open(self.folder / 'threads.jsonl', 'a', encoding='utf-8') as threads_out:
            while not self.stop_flag.is_set():
                row = {'t': round(time.time(), 1), 'avail_gb': round(psutil.virtual_memory().available / 2 ** 30, 2), 'x4': {}}
                try:
                    row['pagefile_gb'] = round(psutil.swap_memory().used / 2 ** 30, 2)
                except (RuntimeError, OSError):       # it reads a performance counter: the 28 Nov laptop has them off
                    pass
                battery = psutil.sensors_battery() if hasattr(psutil, 'sensors_battery') else None
                if battery is not None:
                    row['plugged'], row['battery_pct'] = battery.power_plugged, battery.percent
                for proc in psutil.process_iter(['pid', 'name']):
                    if (proc.info.get('name') or '').lower() == 'x4.exe':
                        try:
                            m = proc.memory_info()
                            row['x4'][str(proc.pid)] = {'rss_gb': round(m.rss / 2 ** 30, 2), 'private_gb': round(getattr(m, 'private', m.vms) / 2 ** 30, 2),
                                                        'faults': getattr(m, 'num_page_faults', None)}
                        except psutil.Error:
                            continue
                        try:                       # its game clock (read only): how fast game time runs
                            clock = clocks.get(proc.pid) or clocks.setdefault(proc.pid, X4Clock(proc.pid))
                            row['x4'][str(proc.pid)]['game'], row['x4'][str(proc.pid)]['real'] = clock.read()
                        except OSError:
                            clocks.pop(proc.pid, None)
                        if time.time() >= next_threads.get(proc.pid, 0):
                            next_threads[proc.pid] = time.time() + self.thread_every
                            self.thread_row(threads_out, proc, clocks.get(proc.pid), known)
                out.write(json.dumps(row) + '\n')
                out.flush()
                if self.fired:
                    row['watchdog'] = self.fired
                self.stop_flag.wait(self.every)

    def thread_row(self, out, proc, clock, known):
        """Every thread of one X4: its processor seconds so far, and for a thread not seen before its start address (an
        RVA of X4.exe) and description: which of X4's threads do the work (threads.jsonl)."""
        try:
            threads = proc.threads()
        except Exception:                       # psutil.Error: the process ended
            return
        base = clock.base if clock else None
        if base and (proc.pid, 'size') not in known:
            known[(proc.pid, 'size')] = module_size(proc.pid, base)
        size = known.get((proc.pid, 'size')) or 0
        new = {}
        for t in threads:
            if (proc.pid, t.id) not in known:
                known[(proc.pid, t.id)] = True
                new[str(t.id)] = list(thread_facts(t.id, base, size)) if base else [None, '']
        out.write(json.dumps({'t': round(time.time(), 1), 'pid': str(proc.pid), 'cpu': {str(t.id): round(t.user_time + t.system_time, 3)
                                                                                      for t in threads}, 'new': new}) + '\n')
        out.flush()

    def kill_x4(self, psutil=None):
        if psutil is None:
            import psutil
        for proc in psutil.process_iter(['pid', 'name', 'cmdline']):
            try:
                cmd = ' '.join(proc.info.get('cmdline') or []).replace('/', '\\').lower()
                if (proc.info.get('name') or '').lower() == 'x4.exe' and marks_match(cmd, self.marks):
                    proc.kill()
                    print(time.strftime('%H:%M:%S ') + 'memory watchdog: X4 pid %s stopped' % proc.pid, flush=True)
            except psutil.Error:
                pass

    def stop(self):
        self.stop_flag.set()
        for p in self.procs:
            try:
                p.terminate()
                p.wait(20)
            except (OSError, subprocess.TimeoutExpired):
                pass
        if self.thread:
            self.thread.join(20)
        if self.guard_thread:
            self.guard_thread.join(20)


X4_GAME_TIME_RVA, X4_REAL_TIME_RVA = 0x6b60e38, 0x6b60e40   # X4 9.00's TimerBase doubles (lockstep_gate.c GAME_RVA, REAL_RVA)


class X4Clock:
    """X4 9.00's game time and real time, read from another process (ReadProcessMemory; nothing is written): how fast the
    game's clock runs in plain X4, which has no tick record of its own."""

    def __init__(self, pid):
        import ctypes
        from ctypes import wintypes
        self.ctypes = ctypes
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        psapi = ctypes.WinDLL('psapi')
        self.k.OpenProcess.restype = wintypes.HANDLE
        self.k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        self.k.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
        self.k.CloseHandle.argtypes = [wintypes.HANDLE]
        psapi.EnumProcessModulesEx.argtypes = [wintypes.HANDLE, ctypes.POINTER(ctypes.c_void_p), wintypes.DWORD,
                                               ctypes.POINTER(wintypes.DWORD), wintypes.DWORD]
        self.h = self.k.OpenProcess(0x0400 | 0x0010, False, int(pid))        # PROCESS_QUERY_INFORMATION | PROCESS_VM_READ
        if not self.h:
            raise OSError('OpenProcess %s' % pid)
        mods, need = (ctypes.c_void_p * 1)(), wintypes.DWORD()
        if not psapi.EnumProcessModulesEx(self.h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3) or not mods[0]:
            self.close()
            raise OSError('EnumProcessModulesEx %s' % pid)
        self.base = mods[0]                                                  # the first module: X4.exe

    def word(self, rva):
        value, got = self.ctypes.c_double(), self.ctypes.c_size_t()
        if not self.k.ReadProcessMemory(self.h, self.base + rva, self.ctypes.byref(value), 8, self.ctypes.byref(got)) or got.value != 8:
            raise OSError('ReadProcessMemory')
        return value.value

    def read(self):
        return self.word(X4_GAME_TIME_RVA), self.word(X4_REAL_TIME_RVA)

    def close(self):
        if self.h:
            self.k.CloseHandle(self.h)
            self.h = None


def thread_facts(tid, base, size):
    """(start address as an RVA of X4.exe, or 'other' outside it; the thread's description) of a thread of X4: where its
    work comes from. Read only (OpenThread for query, NtQueryInformationThread 9 = the Win32 start address)."""
    import ctypes
    from ctypes import wintypes
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    nt = ctypes.WinDLL('ntdll')
    k.OpenThread.restype = wintypes.HANDLE
    k.OpenThread.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    h = k.OpenThread(0x0040 | 0x0800, False, int(tid))     # THREAD_QUERY_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION
    if not h:
        return None, ''
    try:
        start = ctypes.c_void_p()
        nt.NtQueryInformationThread.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p]
        rva = None
        if nt.NtQueryInformationThread(h, 9, ctypes.byref(start), ctypes.sizeof(start), None) == 0 and start.value:
            rva = ('0x%x' % (start.value - base)) if base <= start.value < base + size else 'other'
        desc = ''
        try:
            text = wintypes.LPWSTR()
            k.GetThreadDescription.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.LPWSTR)]
            if k.GetThreadDescription(h, ctypes.byref(text)) >= 0 and text.value:
                desc = text.value
            k.LocalFree.argtypes = [ctypes.c_void_p]
            k.LocalFree(ctypes.cast(text, ctypes.c_void_p))
        except (AttributeError, OSError):
            pass
        return rva, desc
    finally:
        k.CloseHandle(h)


def module_size(pid, base):
    """The size of X4.exe's image in that process (GetModuleInformation); 0 when unknown."""
    import ctypes
    from ctypes import wintypes

    class Info(ctypes.Structure):
        _fields_ = [('base', ctypes.c_void_p), ('size', wintypes.DWORD), ('entry', ctypes.c_void_p)]
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    psapi = ctypes.WinDLL('psapi')
    k.OpenProcess.restype = wintypes.HANDLE
    k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    psapi.GetModuleInformation.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, wintypes.DWORD]
    h = k.OpenProcess(0x0400 | 0x0010, False, int(pid))
    if not h:
        return 0
    try:
        info = Info()
        return info.size if psapi.GetModuleInformation(h, ctypes.c_void_p(base), ctypes.byref(info), ctypes.sizeof(info)) else 0
    finally:
        k.CloseHandle(h)


def qpc_ms():
    """The performance counter in milliseconds (PresentMon's --qpc_time_ms clock)."""
    import ctypes
    count, freq = ctypes.c_int64(), ctypes.c_int64()
    ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(count))
    ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(freq))
    return count.value * 1000.0 / freq.value


def clock_pair():
    """time.time() and the performance counter read together: converts the relay's stamps to PresentMon's clock."""
    a = time.time()
    q = qpc_ms()
    b = time.time()
    return {'time': (a + b) / 2, 'qpc_ms': q}


def first_line(path):
    """The first line of a file ('Logfile started, time ...' of an X4 log: its start to the second), None without one."""
    try:
        with open(path, 'rb') as f:
            line = f.readline().decode('latin-1').strip()
        return line or None
    except OSError:
        return None


class LogTail:
    """New lines of a growing X4 log: the stamp of the last line (X4's game time in seconds: the start menu's scene from
    0, and from 0 again once a save is loaded) and how often it went back (a load)."""

    def __init__(self, path):
        self.path, self.pos, self.stamp, self.text, self.resets = Path(path), 0, None, '', 0

    def read(self):
        try:
            with open(self.path, 'rb') as f:
                f.seek(self.pos)
                data = f.read()
                self.pos = f.tell()
        except OSError:
            return ''
        text = data.decode('latin-1')
        for m in STAMP.finditer(text):
            value = float(m.group(1))
            if self.stamp is not None and value < self.stamp - 1.0:
                self.resets += 1
            self.stamp = value
        self.text += text if len(self.text) < 1 << 20 else ''
        return text


STAMP = re.compile(r'(?m)^\[[^\]\r\n]*\]\s+(\d+(?:\.\d+)?)\s')


def vanilla_main(spec, job):
    """(There.) Plain X4 for comparison: a fresh game view of the installation with the official DLCs only (no extension of
    ours), a fresh disposable profile with the launcher's windowed config and the save in save_009, X4 started as the
    launcher starts a client (the same arguments but no extension; out of power throttling, below normal priority, no
    focus), the save loaded from the start menu by a key or a click sent as window messages (ui_window_input: X4's input
    imports pointed at stubs while it loads, restored before the measurement), then --minutes at rest: X4's game time
    from its log stamps against the wall clock, the process's processor time, PresentMon's frames (PC side). Nothing is
    deleted: the view and the profile stay; both must be new."""
    tree = Path(spec['tree'])
    sys.path[:0] = [str(tree / 'src'), str(tree / 'tools/dev')]
    from lockstep.launcher import game, profile, session, steam
    import station_walk_test
    import ui_window_input
    import psutil
    shots = job / 'shots'
    shots.mkdir(exist_ok=True)
    say = lambda text: print(time.strftime('%H:%M:%S ') + text, flush=True)   # noqa: E731
    install = game.find_install()
    game.verify_exe(install)
    view, pid_profile = Path(spec['view']), int(spec['profile'])
    if view.exists():
        raise SystemExit('%s exists: a vanilla run takes a new view (nothing is deleted)' % view)
    pdir = profile.profile_dir(pid_profile)
    reuse = pdir.exists()
    if reuse and not spec.get('reuse_profile'):
        raise SystemExit('profile %s exists (%s): a vanilla run takes a profile never used here, or --reuse-profile (its config, '
                         'content and save_009 written over; nothing is deleted)' % (pid_profile, pdir))
    game.create_view(install, view)
    extensions = sorted(p.name for p in (view / 'extensions').iterdir())
    say('view %s of %s: extensions %s' % (view, install, ', '.join(extensions)))
    if any(not e.startswith('ego_dlc_') for e in extensions):
        raise SystemExit('the view has extensions besides the official DLCs: %s' % extensions)
    width, height = (int(v) for v in spec.get('size', '960x540').split('x'))
    if reuse:                                          # profile.prepare would wipe it: the same three files written over instead
        profile.refuse_in_use(pid_profile)
        (pdir / 'save').mkdir(exist_ok=True)
        (pdir / 'config.xml').write_text(profile.config_xml(width, height))
        (pdir / 'content.xml').write_text(profile.content_xml(game.dlc_ids(view)))
        shutil.copyfile(spec['snapshot'], pdir / 'save' / profile.SNAPSHOT_SLOT)
        say('profile %s reused: config.xml, content.xml and save/%s written over' % (pid_profile, profile.SNAPSHOT_SLOT))
    else:
        profile.prepare(pid_profile, game.dlc_ids(view), width, height, spec['snapshot'])
    say('profile %s: %s, content.xml %s' % (pid_profile, pdir, (pdir / 'content.xml').read_text(encoding='utf-8').strip()))
    old_first = first_line(pdir / 'vanilla.log')        # a reused profile's log of the last run, until X4 starts its own
    cmd = [str(view / 'X4.exe'), '-personalfolderid', str(pid_profile), '-skipintro', '-noworkshopsync', '-nocputhrottle',
           '-seed:%d' % int(spec.get('seed', 276944566)), '-debug', 'scripts', '-logfile', 'vanilla.log']
    proc = subprocess.Popen(cmd, cwd=view, env=steam.client_environment(), startupinfo=session.no_activate_startup())
    session.full_speed(proc)
    import release_check
    release_check.below_normal([proc.pid])
    say('X4 pid %d: %s' % (proc.pid, ' '.join(cmd[1:])))
    tail = LogTail(pdir / 'vanilla.log')
    result = {'pid': proc.pid, 'view': str(view), 'profile': pid_profile, 'extensions': extensions, 'command': cmd[1:]}
    x4 = psutil.Process(proc.pid)
    try:
        deadline = time.time() + 300
        while first_line(pdir / 'vanilla.log') in (None, old_first):     # X4 has begun its own log
            if proc.poll() is not None or time.time() > deadline:
                raise SystemExit('X4 wrote no log of its own (exit %s)' % proc.poll())
            time.sleep(0.5)
        while 'Entering startmenu' not in tail.text:
            tail.read()
            if proc.poll() is not None or time.time() > deadline:
                raise SystemExit('X4 did not reach the start menu (exit %s)' % proc.poll())
            time.sleep(1)
        say('start menu')
        time.sleep(float(spec.get('menu_wait_s', 15)))
        station_walk_test.window_shot(proc.pid, shots / 'menu.png')
        hwnd = ui_window_input.mouse(proc.pid).hwnd
        menu_rss = x4.memory_info().rss
        tail.read()
        menu_resets = tail.resets
        loaded_at = None

        def loading():
            """The load has begun: the game time runs, or X4 grew by a gigabyte (the universe being read)."""
            tail.read()
            return tail.resets > menu_resets or x4.memory_info().rss > menu_rss + 2 ** 30

        def do(n, action):
            action = action.strip()
            if action == 'enter':
                say('load: Enter (%s)' % ui_window_input.act(proc.pid, ('key', 0x0d)))
            elif action.startswith('key:'):
                say('load: key (%s)' % ui_window_input.act(proc.pid, ('key', int(action[4:], 0))))
            elif action.startswith('click:'):
                fx, fy = (float(v) for v in action[6:].split(','))
                say('load: click (%s)' % ui_window_input.act(proc.pid, ('click', fx, fy)))
            time.sleep(3)
            station_walk_test.window_shot(proc.pid, shots / ('load-%d.png' % n))
            wait = time.time() + float(spec.get('load_wait_s', 20))
            while time.time() < wait:
                if loading():
                    return True
                time.sleep(1)
            return False
        try:
            begun = False
            actions = [a for a in spec.get('load', 'enter').split(';') if a.strip()]
            for n, action in enumerate(actions):
                begun = do(n, action)
                if begun:
                    break
            # more actions from the PC side while X4 waits at the menu: lines appended to job/actions.txt (each followed
            # by a picture load-<n>.png), up to interactive_s seconds
            seen, n, until = 0, len(actions), time.time() + float(spec.get('interactive_s', 0))
            while not begun and time.time() < until and proc.poll() is None:
                try:
                    lines = (job / 'actions.txt').read_text(encoding='utf-8').splitlines()
                except OSError:
                    lines = []
                for action in lines[seen:]:
                    seen += 1
                    begun = do(n, action)
                    n += 1
                    if begun:
                        break
                time.sleep(2)
            if begun:
                say('load begun')
                deadline = time.time() + 900
                while time.time() < deadline and proc.poll() is None:
                    tail.read()
                    if tail.resets > menu_resets and (tail.stamp or 0) > 1.0:   # game time from 0 again, running: loaded
                        loaded_at = time.time()
                        break
                    time.sleep(2)
        finally:
            ui_window_input.release(proc.pid)              # X4's own input imports back before anything is measured
            say('window input released (window %x)' % hwnd)
        if not loaded_at:
            station_walk_test.window_shot(proc.pid, shots / 'not-loaded.png')
            raise SystemExit('the save did not load (no game time in the log): see shots')
        say('loaded: game time %.1f s' % tail.stamp)
        time.sleep(float(spec.get('settle_s', 60)))
        station_walk_test.window_shot(proc.pid, shots / 'settled.png')
        timer = X4Clock(proc.pid)                          # X4's game time, read from its memory once a second
        pairs, end = [], time.time() + float(spec['minutes']) * 60
        cpu0, clock0 = x4.cpu_times(), clock_pair()
        game0 = timer.read()[0]
        while time.time() < end and proc.poll() is None:
            tail.read()
            pairs.append((time.time(), timer.read()[0]))
            time.sleep(1)
        cpu1, clock1, game1 = x4.cpu_times(), clock_pair(), timer.read()[0]
        timer.close()
        station_walk_test.window_shot(proc.pid, shots / 'end.png')
        mods = sorted({Path(m.path).name.lower() for m in x4.memory_maps() if m.path.lower().endswith('.dll')})
        ours = [m for m in mods if 'x4lan' in m or 'lockstep' in m or 'x4mp' in m]
        result.update({'loaded_at': loaded_at, 'window': {'t0': clock0['time'], 't1': clock1['time'], 'qpc0': clock0['qpc_ms'],
                                                          'qpc1': clock1['qpc_ms']},
                       'game0': game0, 'game1': game1, 'game_rate': game_rate(pairs), 'cpu_s': (cpu1.user + cpu1.system) - (cpu0.user + cpu0.system),
                       'modules_of_ours': ours, 'x4lan_rows': tail.text.count('[X4LAN]'), 'stamp_pairs': len(pairs)})
        say('measured %.0f s: game time %.1f -> %.1f (rate %s), processor %.1f s, modules of ours: %s' % (
            clock1['time'] - clock0['time'], game0 or 0, game1 or 0, result['game_rate'], result['cpu_s'], ours or 'none'))
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait(60)
        (job / 'vanilla.json').write_text(json.dumps(result, indent=1), encoding='utf-8')
        try:
            shutil.copyfile(pdir / 'vanilla.log', job / 'vanilla.log')
        except OSError:
            pass
    return 0


def remote_main(args):
    job = Path(args.job)
    spec = json.loads((job / 'job.json').read_text(encoding='utf-8'))
    out = open(job / 'out.log', 'a', encoding='utf-8', buffering=1)
    sys.stdout = sys.stderr = out
    print(time.strftime('%H:%M:%S ') + 'driver: %s in %s, session %s' % (spec['kind'], spec['tree'], os.environ.get('SESSIONNAME')))
    samplers = Samplers(job / 'samples', floor_gb=spec.get('memory_floor_gb') or 0.0, marks=spec.get('marks') or ()).start()
    (job / 'samples' / 'clock.json').write_text(json.dumps(clock_pair()), encoding='utf-8')
    code = 2
    try:
        os.chdir(spec['tree'])
        os.environ.update(spec.get('env') or {})
        if spec['kind'] == 'release_check':
            sys.path.insert(0, str(Path(spec['tree']) / 'tools/dev'))
            import release_check as rc
            allow_profiles(rc, spec['profiles'])
            if spec.get('plan') == 'still':        # perf with no flight: every ship at rest as continued (plain X4's situation)
                rc.perf_plan = lambda end, start=300, cycle=1800: []
                print('driver: the perf plan is empty (--plan still): the ships stay at rest')
            code = rc.main(spec['argv'])
        elif spec['kind'] == 'vanilla':
            code = vanilla_main(spec, job)
        else:
            code = subprocess.run([sys.executable, str(Path(spec['tree']) / 'tools/x4ls.py'), *spec['argv']], cwd=spec['tree'],
                                  stdout=out, stderr=subprocess.STDOUT).returncode
    except SystemExit as stop:
        code = stop.code if isinstance(stop.code, int) else 2
        print('driver: exit %s' % stop.code)
    except BaseException:
        import traceback
        traceback.print_exc()
    finally:
        samplers.stop()
        print(time.strftime('%H:%M:%S ') + 'driver: done, exit %s' % code)
        (job / 'done').write_text(json.dumps({'code': code, 'ended': time.strftime('%Y-%m-%d %H:%M:%S')}), encoding='utf-8')
    return code


# ---------------------------------------------------------------------------------------------------------------------
# This PC's side.
class Laptop:
    def __init__(self, args):
        self.args = args
        self.r = Remote(args.host, args.root)
        self.base = win(args.root, args.name) if getattr(args, 'name', None) else None
        self.python = args.remote_python or win(args.root, VENV, 'Scripts', 'python.exe')

    # -- the release line
    def push(self):
        a = self.args
        self.r.mkdir(self.base)
        if a.commit:
            self.push_tree(a.commit)
        if a.dll:
            self.push_dir_files({Path(a.dll).name: Path(a.dll)}, win(self.base, 'dll'))
        if a.save:
            files = {p.relative_to(a.save).as_posix(): p for p in sorted(Path(a.save).rglob('*')) if p.is_file()}
            self.push_dir_files(files, win(self.base, 'save'))
        self.ensure_python()
        return 0

    def push_tree(self, commit):
        full = subprocess.run(['git', '-C', str(self.args.git), 'rev-parse', commit + '^{commit}'], capture_output=True, text=True,
                              check=True).stdout.strip()
        repo = win(self.base, 'repo')
        have = self.r.ps('$m = %s; if (Test-Path $m) { Get-Content -Raw $m } elseif (Test-Path %s) { "OTHER" } else { "" }' % (
            ps_literal(win(repo, MARKER)), ps_literal(repo))).strip()
        if have == full:
            log('tree %s: there already (%s)' % (full[:12], repo))
            return
        if have:                          # never replaced (no recursive deletes): push it under a fresh --name
            raise SystemExit('%s holds %s, not %s: push this commit under a fresh --name' % (repo, have[:12] or 'another tree', full[:12]))
        with fresh_folder() as tmp:
            tar = Path(tmp) / 'tree.tar'
            subprocess.run(['git', '-C', str(self.args.git), 'archive', '--format=tar', '-o', str(tar), full], check=True)
            log('tree %s: %d MB to %s' % (full[:12], tar.stat().st_size >> 20, repo))
            self.r.put(tar, win(self.base, 'tree.tar'))
            tar.unlink()                  # the one file this call wrote (34 MB); the folder stays
        self.r.ps('$r = %s; New-Item -ItemType Directory -Path $r | Out-Null; '
                  '& tar.exe -xf %s -C $r; if ($LASTEXITCODE) { throw "tar $LASTEXITCODE" }; Set-Content -LiteralPath %s -Value %s -NoNewline; '
                  'Remove-Item -LiteralPath %s' % (ps_literal(repo), ps_literal(win(self.base, 'tree.tar')), ps_literal(win(repo, MARKER)),
                                                   ps_literal(full), ps_literal(win(self.base, 'tree.tar'))), timeout=1800)
        log('tree %s: unpacked' % full[:12])

    def push_dir_files(self, files, remote_dir):
        local = {rel: sha256(p) for rel, p in files.items()}
        there = self.r.hashes(remote_dir)
        todo = push_plan(local, there)
        for rel in todo:
            target = win(remote_dir, rel)
            self.r.mkdir(target.rsplit('\\', 1)[0])
            self.r.put(files[rel], target)
        after = self.r.hashes(remote_dir)
        bad = [rel for rel in local if after.get(rel) != local[rel]]
        if bad:
            raise SystemExit('%s: copies differ after the push: %s' % (remote_dir, ', '.join(bad)))
        log('%s: %d files, %d pushed, sha256 equal (%s)' % (remote_dir, len(local), len(todo),
                                                          ', '.join('%s %s' % (rel, h[:8]) for rel, h in sorted(local.items()))))

    def ensure_python(self):
        venv = win(self.args.root, VENV)
        # 'Continue': a native command's stderr (the failed import) is no terminating error then (Windows PowerShell 5.1)
        out = self.r.ps('$ErrorActionPreference = "Continue"; $v = %s; '
                        'if (-not (Test-Path (Join-Path $v "Scripts\\python.exe"))) { & python -m venv $v; if ($LASTEXITCODE) { throw "venv" } }; '
                        '$py = Join-Path $v "Scripts\\python.exe"; & $py -c "import psutil" 2>$null; '
                        'if ($LASTEXITCODE) { & $py -m pip install --disable-pip-version-check -q psutil 2>&1 | Out-String }; '
                        '& $py -c "import sys, psutil; print(sys.version.split()[0], psutil.__version__)"' % ps_literal(venv), timeout=900, check=False)
        log('python there (%s): %s' % (venv, out.strip().splitlines()[-1] if out.strip() else 'no answer'))

    # -- state
    def facts(self):
        return self.r.ps_json(FACTS_PS, timeout=120)

    def probe(self):
        """The user's session: idle time, monitors (a pythonw task: no window)."""
        job = 'probe-%s' % time.strftime('%Y%m%d-%H%M%S')
        folder = win(self.args.root, 'laptop-run-probe')
        out_file = win(folder, job + '.json')
        self.r.mkdir(folder)
        self.put_tool(win(folder, 'laptop_run.py'))
        pyw = self.python[:-len('python.exe')] + 'pythonw.exe'
        args = ' '.join(cmd_arg(a) for a in (win(folder, 'laptop_run.py'), 'session-probe', '--out', out_file))
        try:
            self.run_task(TASK_PREFIX + job, pyw, args, 'laptop_run session probe')
            for _ in range(30):
                text = self.r.ps('$f = %s; if (Test-Path $f) { Get-Content -Raw $f; Remove-Item $f }' % ps_literal(out_file), check=False).strip()
                if text.startswith('{'):
                    return json.loads(text)
                time.sleep(2)
        finally:
            self.delete_task(TASK_PREFIX + job)
        return None

    def state(self):
        print(self.r.ps(STATE_PS, timeout=180).rstrip())
        facts = self.facts()
        print('mode      AC = %s, DC = %s' % (overlay_name(facts.get('overlay_ac')), overlay_name(facts.get('overlay_dc'))))
        probe = self.probe()
        if probe:
            print('user      idle %.0f s, window in front: %r, monitors: %s' % (probe['idle_s'], probe['front'], '; '.join(
                '%s %s%s' % (m['device'], 'x'.join(str(v) for v in (m['rect'][2] - m['rect'][0], m['rect'][3] - m['rect'][1])),
                             ' primary' if m['primary'] else '') for m in probe['monitors'])))
        else:
            print('user      no session probe (nobody logged on there?)')
        return 0

    # -- tasks
    def run_task(self, name, command, arguments, description, hours=6):
        user = self.facts_user()
        with fresh_folder() as tmp:
            xml = Path(tmp) / (name + '.xml')
            xml.write_text(task_xml(command, arguments, user, description, hours), encoding='utf-16')
            remote = win(self.args.root, name + '.xml')
            self.r.put(xml, remote)
        try:
            self.r.ssh('schtasks /Create /XML %s /TN %s /F' % (remote, name))
        finally:
            self.r.ssh('del /q %s' % remote, check=False)
        self.r.ssh('schtasks /Run /TN %s' % name)

    def delete_task(self, name):
        self.r.ssh('schtasks /Delete /TN %s /F' % name, check=False)

    def facts_user(self):
        if not getattr(self, '_user', None):
            self._user = self.r.ssh('whoami').strip()
        return self._user

    def subfolders(self, path):
        """The names of a folder's subfolders there ([] when it does not exist)."""
        out = self.r.ps('if (Test-Path -LiteralPath %s) { Get-ChildItem -LiteralPath %s -Directory -Name }' % (
            ps_literal(path), ps_literal(path)), check=False)
        return [line.strip() for line in (out or '').splitlines() if line.strip()]

    def free_lanes(self, default):
        """The default lanes there, or a fresh one beside it when it still holds game views (printed)."""
        path, skipped = pick_lanes(default, self.subfolders)
        for old, views in skipped:
            log('lanes there: %s holds game views (%s), not used' % (old, ', '.join(views)))
        if skipped:
            log('lanes there: %s' % path)
        return path

    def put_tool(self, remote):
        self.r.put(Path(__file__), remote)

    # -- jobs
    def preflight(self, clients):
        a = self.args
        facts = self.facts()
        mine = [a.lanes, self.base]
        foreign = foreign_x4([{'pid': x.get('pid'), 'cmd': x.get('cmd')} for x in facts.get('x4') or []], mine)
        why = []
        if foreign:
            why.append('X4 there that is not this job\'s: %s' % ', '.join('pid %s %s' % (p['pid'], (p['cmd'] or '')[:80]) for p in foreign))
        need = memory_need(facts.get('free_gb') or 0, clients, a.min_free_gb_per_x4)
        if need:
            why.append(need)
        if (LOCKS / 'USER-PLAYING.txt').exists():
            probe = self.probe()
            if probe is None or probe['idle_s'] < a.idle_s:
                why.append('USER-PLAYING.txt and the laptop\'s user was active %s s ago' % ('?' if probe is None else '%.0f' % probe['idle_s']))
        return facts, why

    def wait_ready(self, clients):
        deadline = time.time() + self.args.wait_min * 60
        said = None
        while True:
            facts, why = self.preflight(clients)
            if not why:
                return facts
            if time.time() > deadline:
                raise SystemExit('the laptop is not ready: %s' % '; '.join(why))
            if why != said:
                log('waiting: %s' % '; '.join(why))
                said = why
            time.sleep(60)

    def presentmon_start(self, job_dir, seconds):
        """PresentMon (--presentmon: the official console build, GameTechDev/PresentMon) over ssh for every X4.exe of the
        job: the ssh session there is elevated (ETW needs it), the job's task is not. Its CSV goes to samples."""
        pm = self.args.presentmon
        command = ('%s --process_name X4.exe --output_file %s --qpc_time_ms --v2_metrics --no_console_stats --session_name '
                   'x4mp_laptoprun --stop_existing_session --timed %d --terminate_after_timed' % (
                       cmd_arg(pm), cmd_arg(win(job_dir, 'samples', 'presentmon.csv')), int(seconds)))
        self.r.mkdir(win(job_dir, 'samples'))
        proc = subprocess.Popen(['ssh', *SSH_OPTS, self.r.host, command], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        log('PresentMon there: %s' % pm)
        return proc

    def presentmon_stop(self, proc):
        if proc is None:
            return
        self.r.ssh('%s --terminate_existing_session --session_name x4mp_laptoprun' % cmd_arg(self.args.presentmon), check=False)
        try:
            proc.wait(60)
        except subprocess.TimeoutExpired:
            proc.kill()

    def job(self, kind, argv, clients, label, env=None, extra=None):
        a = self.args
        stamp = time.strftime('%Y%m%d-%H%M%S')
        name = '%s-%s%s' % (label, stamp, a.tag or '')
        job_dir = win(self.base, 'jobs', name)
        local = Path(a.out or ROOT / '.local/laptop-runs') / a.name / name
        lock = Lock(a.lock_name, a.lock_what or '%s %s on the laptop, lanes %s' % (label, a.name, a.lanes))
        lock.acquire()
        task = TASK_PREFIX + name
        onedrive = []
        started, pm = False, None
        try:
            # OneDrive first: its memory then counts as free in the check (it is started again after the job)
            onedrive = self.facts().get('onedrive') or [] if a.onedrive == 'stop' else []
            if onedrive:
                self.r.ps('Stop-Process -Id %s -Force' % ','.join(str(p['pid']) for p in onedrive), check=False)
                log('OneDrive stopped for the run (pid %s)' % ','.join(str(p['pid']) for p in onedrive))
                time.sleep(5)
            facts = self.wait_ready(clients)
            log('laptop: power %s, battery %s%%, mode AC %s / DC %s, free %.1f of %.1f GB, plan %s' % (
                facts.get('power_line'), facts.get('battery_pct'), overlay_name(facts.get('overlay_ac')), overlay_name(facts.get('overlay_dc')),
                facts.get('free_gb') or 0, facts.get('total_gb') or 0, (facts.get('plan') or '').split('(')[-1].rstrip(')')))
            self.r.mkdir(job_dir)
            tool = win(self.base, 'laptop_run.py')
            self.put_tool(tool)
            spec = {'kind': kind, 'tree': win(self.base, 'repo'), 'argv': argv, 'profiles': list(a.profiles), 'env': env or {},
                    'memory_floor_gb': a.memory_floor_gb, 'marks': [a.lanes] + list((extra or {}).get('marks', []))}
            spec.update({k: v for k, v in (extra or {}).items() if k != 'marks'})
            with fresh_folder() as tmp:
                (Path(tmp) / 'job.json').write_text(json.dumps(spec, indent=1), encoding='utf-8')
                self.r.put(Path(tmp) / 'job.json', win(job_dir, 'job.json'))
            command, arguments = driver_command(self.python, tool, job_dir, 'laptop_run ' + name)
            log('job %s: %s %s' % (name, kind, ' '.join(argv) or json.dumps(extra or {})))
            if a.presentmon:
                pm = self.presentmon_start(job_dir, a.timeout_min * 60)
            self.run_task(task, command, arguments, 'laptop_run %s (%s)' % (name, a.lock_name), hours=max(1, int(a.timeout_min / 60) + 1))
            started = True
            try:
                code = self.wait(job_dir, a.timeout_min * 60)
            finally:
                self.presentmon_stop(pm)
            local.mkdir(parents=True, exist_ok=True)
            self.fetch(job_dir, local)
            log('job %s: exit %s; fetched to %s' % (name, code, local))
            for line in summary_lines([local]):
                print(line)
            return code if isinstance(code, int) else 2
        except BaseException:
            if started:
                log('stopping the job\'s processes there (by its tree and lanes path)')
                self.stop()
            raise
        finally:
            self.delete_task(task)
            if onedrive and a.onedrive == 'stop':
                exe = onedrive[0].get('exe') or 'C:\\Program Files\\Microsoft OneDrive\\OneDrive.exe'
                try:
                    self.run_task(TASK_PREFIX + 'onedrive-' + stamp, exe, '/background', 'laptop_run: OneDrive back after a run')
                    time.sleep(5)
                    log('OneDrive started again')
                finally:
                    self.delete_task(TASK_PREFIX + 'onedrive-' + stamp)
            lock.release()

    def wait(self, job_dir, limit):
        started, seen = time.time(), 0
        while True:
            text = self.r.ps('$d = %s; $o = Join-Path $d "out.log"; if (Test-Path $o) { Get-Content -LiteralPath $o | Select-Object -Skip %d }; '
                             'if (Test-Path (Join-Path $d "done")) { "@@DONE " + (Get-Content -Raw (Join-Path $d "done")) }' % (ps_literal(job_dir), seen),
                             timeout=120, check=False)
            done = None
            for line in text.splitlines():
                if line.startswith('@@DONE '):
                    done = json.loads(line[7:])
                    continue
                print('  | ' + line, flush=True)
                seen += 1
            if done is not None:
                return done.get('code')
            if time.time() - started > limit:
                raise TimeoutError('the job is over its time (%d min)' % (limit // 60))
            time.sleep(self.args.poll_s)      # each look is a powershell there: rarely, beside a measured run

    def fetch(self, job_dir, local, max_mb=None):
        """The job folder and each run folder its output names: a whole run up to --fetch-max-mb; of a larger one (its raw
        logs stay there) the files up to SMALL_MB each: the profile, the summaries, the census records."""
        max_mb = self.args.fetch_max_mb if max_mb is None else max_mb
        self.r.get(job_dir, local / 'job', recursive=True)
        text = (local / 'job' / 'out.log').read_text(encoding='utf-8', errors='replace') if (local / 'job' / 'out.log').exists() else ''
        for run in run_dirs(text):
            files = file_listing(self.r.ps('$d = %s; $n = (Resolve-Path -LiteralPath $d).Path.Length + 1; Get-ChildItem -LiteralPath $d -Recurse '
                                           '-File | ForEach-Object { "{0}|{1}" -f $_.Length, $_.FullName.Substring($n) }' % ps_literal(run),
                                           check=False))
            mb = sum(files.values()) / 2 ** 20
            target = local / run.rsplit('\\', 1)[-1]
            if mb <= max_mb:
                self.r.get(run, target, recursive=True)
                log('run %s: fetched (%d MB)' % (run, mb))
                continue
            small = small_files(files, SMALL_MB)
            for rel in small:
                self.r.get(win(run, rel), target / rel)
            log('run %s: %d MB there, over --fetch-max-mb %d: its %d files up to %d MB each fetched, the raw logs stay there' % (
                run, mb, max_mb, len(small), SMALL_MB))

    def stop(self):
        marks = [m for m in (self.base, self.args.lanes) if m]
        script = ('$marks = @(%s); Get-CimInstance Win32_Process | Where-Object { $c = $_.CommandLine; $c -and ($marks | Where-Object { $c -like ("*" + $_ + "*") }) } | '
                  'ForEach-Object { "stop pid " + $_.ProcessId + " " + $_.Name; Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }'
                  % ', '.join(ps_literal(m) for m in marks))
        print(self.r.ps(script, check=False).rstrip())


def frame_lines(folder):
    """PresentMon's frames of a fetched job in its measured window: a vanilla job's (vanilla.json), a perf job's (the relay's
    ticks from 600 on, on the performance counter by the driver's clock pair); with the game's pace and processor time."""
    folder, out = Path(folder), []
    samples = folder / 'job' / 'samples'
    text = (samples / 'presentmon.csv').read_text(encoding='utf-8', errors='replace') if (samples / 'presentmon.csv').exists() else ''
    vanilla = folder / 'job' / 'vanilla.json'
    if vanilla.exists():
        v = json.loads(vanilla.read_text(encoding='utf-8'))
        w = v.get('window') or {}
        pm = presentmon_summary(text, w.get('qpc0'), w.get('qpc1')) if text and w else {}
        span = (w.get('t1', 0) - w.get('t0', 0)) or None
        out.append('%-28s game time %.3fx real time (%s -> %s s in %.0f s), processor %.1f ms per wall second%s; ours loaded: %s, '
                   '[X4LAN] rows %s' % ('vanilla', v.get('game_rate') or 0, v.get('game0'), v.get('game1'), span or 0,
                                         1000 * (v.get('cpu_s') or 0) / span if span else 0,
                                         ', %.1f ms per frame' % (1000 * v['cpu_s'] / pm['frames']) if pm and v.get('cpu_s') else '',
                                         v.get('modules_of_ours') or 'none', v.get('x4lan_rows')))
        if pm:
            out.append(presentmon_line('vanilla frames', pm))
        if (samples / 'threads.jsonl').exists() and w:
            out += thread_lines('vanilla threads', thread_breakdown((samples / 'threads.jsonl').read_text(encoding='utf-8').splitlines(),
                                                                    w.get('t0'), w.get('t1')))
        return out
    clock = json.loads((samples / 'clock.json').read_text(encoding='utf-8')) if (samples / 'clock.json').exists() else None
    for inputs in sorted(folder.glob('*/native-inputs.jsonl')):
        window = relay_window(inputs.read_text(encoding='utf-8', errors='replace'))
        if not (text and clock and window):
            continue
        # the relay stamps by time.perf_counter: on Windows the performance counter, PresentMon's clock (ms); the samplers by
        # time.time(), through the driver's clock pair
        q0, q1 = window[0] * 1000.0, window[1] * 1000.0
        t0, t1 = from_qpc(q0, clock), from_qpc(q1, clock)
        pm = presentmon_summary(text, q0, q1)
        rows = (samples / 'memory.jsonl').read_text(encoding='utf-8').splitlines() if (samples / 'memory.jsonl').exists() else []
        rates = clock_rates(rows, t0, t1)
        if pm:
            out.append(presentmon_line('%s frames' % inputs.parent.name, pm) + ', game %.3fx real time (ticks %d..%d)%s' % (
                (window[3] - window[2]) / 30.0 / (window[1] - window[0]), window[2], window[3],
                ''.join('; X4 pid %s game clock %.3fx' % kv for kv in sorted(rates.items()))))
        if (samples / 'threads.jsonl').exists():
            out += thread_lines('%s threads' % inputs.parent.name, thread_breakdown(
                (samples / 'threads.jsonl').read_text(encoding='utf-8').splitlines(), t0, t1))
    return out


def presentmon_line(name, pm):
    ft = pm.get('frametime_ms') or {}
    form = ('%-28s PresentMon: %.1f fps (%d frames in %.0f s), frame time %.1f ms mean, p50 %.1f, p90 %.1f, p99 %.1f, '
            'CPU busy %.1f ms, GPU busy %.1f ms, %d displayed, pid %s')
    return form % (name, pm['fps'] or 0, pm['frames'], pm['span_s'], ft.get('mean', 0), ft.get('p50', 0), ft.get('p90', 0),
                   ft.get('p99', 0), pm['cpubusy_ms'], pm['gpubusy_ms'], pm['displayed'], ','.join(pm['pids']))


def summary_lines(folders):
    """The figures of fetched job folders: each run's release-check-profile.json, the samplers' summaries."""
    out = []
    for folder in folders:
        folder = Path(folder)
        for prof in sorted(folder.glob('*/release-check-profile.json')):
            try:
                out += profile_table(prof.parent.name, json.loads(prof.read_text(encoding='utf-8')))
            except (OSError, ValueError):
                pass
        samples = folder / 'job' / 'samples'
        out += frame_lines(folder)
        if (samples / 'counters.csv').exists():
            c = counters_summary((samples / 'counters.csv').read_text(encoding='utf-8', errors='replace'))
            perf, mhz = c.get('% Processor Performance'), c.get('Processor Frequency')
            parts = []
            if perf and mhz:
                parts.append('processor %.0f%% of base (%.0f MHz effective, %.0f to %.0f)' % (
                    perf['mean'], perf['mean'] * mhz['mean'] / 100, perf['min'] * mhz['mean'] / 100, perf['max'] * mhz['mean'] / 100))
            if c.get('% Processor Time'):
                parts.append('busy %.0f%%' % c['% Processor Time']['mean'])
            if c.get('Available MBytes'):
                parts.append('available memory %.1f GB least' % (c['Available MBytes']['min'] / 1024))
            if c.get('Page Reads/sec'):
                parts.append('hard page reads %.1f/s mean, %.0f max' % (c['Page Reads/sec']['mean'], c['Page Reads/sec']['max']))
            out.append('%-28s %s' % ('samples', ', '.join(parts)))
        if (samples / 'gpu.csv').exists():
            g = gpu_summary((samples / 'gpu.csv').read_text(encoding='utf-8', errors='replace'))
            if g:
                out.append('%-28s %s %s: %s' % ('gpu', g.get('name', '?'), g.get('pstate', ''), ', '.join(
                    '%s %.0f mean (%.0f max)' % (k, v['mean'], v['max']) for k, v in g.items() if isinstance(v, dict))))
        if (samples / 'memory.jsonl').exists():
            m = memory_summary((samples / 'memory.jsonl').read_text(encoding='utf-8').splitlines())
            out.append('%-28s least available %s GB; page file use rose %s GB; X4 %s; on battery: %s' % (
                'memory', m['least_avail_gb'], '-' if m['pagefile_rise_gb'] is None else m['pagefile_rise_gb'],
                '; '.join('pid %s working set %.1f GB, private %.1f GB' % (pid, v['rss_gb'], v['private_gb'])
                          for pid, v in sorted(m['x4'].items())) or 'none seen', m['on_battery']))
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)

    def common(p, name=True):
        p.add_argument('--host', default=HOST)
        p.add_argument('--root', default=REMOTE_ROOT, help='the workspace there (default %s)' % REMOTE_ROOT)
        p.add_argument('--remote-python', help='the Python there (default <root>\\%s\\Scripts\\python.exe, with psutil)' % VENV)
        p.add_argument('--lanes', default=LANES, help='the game views there (default %s)' % LANES)
        if name:
            p.add_argument('--name', required=True, help='the release line folder there: <root>\\<name>')

    def job_options(p):
        p.add_argument('--profiles', default=','.join(map(str, PROFILES)), help='disposable profiles there (default %s)' % ','.join(map(str, PROFILES)))
        p.add_argument('--display', type=int, help='the monitor there (default: the primary one, from the session probe)')
        p.add_argument('--tag', default='', help='a name part of the job (and of a perf run\'s sessions)')
        p.add_argument('--timeout-min', type=float, default=90)
        p.add_argument('--wait-min', type=float, default=120, help='how long a job waits for the laptop to be ready')
        p.add_argument('--min-free-gb-per-x4', type=float, default=12.0, help='free memory a job needs per X4 (default 12)')
        p.add_argument('--idle-s', type=float, default=600, help='while USER-PLAYING.txt exists: the user idle this long')
        p.add_argument('--onedrive', choices=('stop', 'leave'), default='stop')
        p.add_argument('--lock-name', default='X4-Multiplayer-%s' % ROOT.name.split('-')[-1])
        p.add_argument('--lock-what', default='')
        p.add_argument('--out', type=Path, help='local folder of fetched jobs (default .local/laptop-runs)')
        p.add_argument('--fetch-max-mb', type=int, default=400)
        p.add_argument('--poll-s', type=float, default=45, help='how often the job is looked at there (default 45 s)')
        p.add_argument('--presentmon', help='PresentMon 2 console build there (official GameTechDev release): frames of every X4.exe')
        p.add_argument('--memory-floor-gb', type=float, default=1.0,
                       help="the job's X4 are stopped when available memory there stays below this for 15 s (default 1; 0: off)")

    p = sub.add_parser('state', help="the laptop's power, clocks, memory, programs and user")
    common(p, name=False)
    p = sub.add_parser('push', help='a tree, a gate DLL and a save into <root>\\<name>')
    common(p)
    p.add_argument('--commit', help='a commit of --git, pushed as a git archive (not a clone)')
    p.add_argument('--git', type=Path, default=ROOT, help='the repository of --commit (default this checkout)')
    p.add_argument('--dll', type=Path)
    p.add_argument('--save', type=Path, help='a folder: the save, its session.json, overlay/play-recipe.json')
    p = sub.add_parser('doctor', help='x4ls doctor in the pushed tree')
    common(p)
    p = sub.add_parser('perf', help='release_check.py perf there, through a scheduled task')
    common(p)
    job_options(p)
    p.add_argument('--solo', type=int, help='one X4 for this slot (default: every client of the session)')
    p.add_argument('--minutes', type=float, default=6)
    p.add_argument('--save-file', help='the save in <name>\\save (default its one *.xml.gz)')
    p.add_argument('--plan', choices=('perf', 'still'), default='perf',
                   help="perf: the release check's flight plan; still: no flight, the ships at rest as continued (to compare with plain "
                        "X4, which has no plan; the overlay builder refuses a second native_gate_ui_replay_script)")
    p.add_argument('--size', help='client window size (release_check default 960x540)')
    p.add_argument('extra', nargs='*', help='more release_check perf arguments (after --)')
    p = sub.add_parser('play', help='x4ls play there, through a scheduled task')
    common(p)
    job_options(p)
    p.add_argument('--solo', type=int)
    p.add_argument('--clients', type=int, default=2)
    p.add_argument('--overlay', required=True, help='the play overlay there')
    p.add_argument('--snapshot', required=True, help='the snapshot there')
    p.add_argument('--size', default='960x540')
    p.add_argument('extra', nargs='*', help='more x4ls play arguments (after --)')
    p = sub.add_parser('x4ls', help='any x4ls command there through a scheduled task, e.g. host for a game across this PC and the '
                                    'laptop (its output, the join code among it, is printed as it comes)')
    common(p)
    job_options(p)
    p.add_argument('--clients', type=int, default=1, help='the X4 it starts there (for the memory check; default 1)')
    p.add_argument('--env', action='append', default=[], metavar='KEY=VALUE',
                   help='an X4LS_* variable for the command there (repeatable), e.g. X4LS_OWN_PROFILE=C:/x4mp/own')
    p.add_argument('extra', nargs='+', help='the x4ls command and its arguments (after --)')
    p = sub.add_parser('vanilla', help='plain X4 there for comparison: no extension of ours, no gate (see vanilla_main)')
    common(p)
    job_options(p)
    p.add_argument('--snapshot', required=True, help='the save there to load (e.g. the session-save.xml.gz a perf run continued)')
    p.add_argument('--profile', type=int, default=45854, help='a disposable profile never used there (default 45854)')
    p.add_argument('--view', help='a new game view there (default C:\\x4ls-lanes-vanilla-<time>\\c1)')
    p.add_argument('--minutes', type=float, default=6)
    p.add_argument('--settle-s', type=float, default=60, help='after the load, before the measurement (default 60)')
    p.add_argument('--load', default='enter', help="the start menu's load: 'enter', 'key:VK', 'click:FX,FY', several by ';'")
    p.add_argument('--interactive-s', type=float, default=0, help="then wait this long for actions appended to the job's actions.txt")
    p.add_argument('--size', default='960x540')
    p.add_argument('--seed', type=int, default=276944566)
    p.add_argument('--reuse-profile', action='store_true', help='a profile used before: its config, content and save_009 written over')
    p = sub.add_parser('stop', help="this tool's processes there: by the tree's and the lanes' path in the command line")
    common(p)
    p = sub.add_parser('summary', help='the figures of fetched jobs (no ssh)')
    p.add_argument('folders', nargs='+', type=Path)
    p = sub.add_parser('remote', help='(there) the driver of a job')
    p.add_argument('--job', required=True)
    p = sub.add_parser('session-probe', help='(there, in the user session) idle time and monitors')
    p.add_argument('--out', required=True)
    args = parser.parse_args(argv)

    if args.command == 'remote':
        return remote_main(args)
    if args.command == 'session-probe':
        return session_probe(args)
    if args.command == 'summary':
        for line in summary_lines(args.folders):
            print(line)
        return 0
    if hasattr(args, 'profiles') and isinstance(args.profiles, str):
        args.profiles = tuple(int(p) for p in args.profiles.split(',') if p)
    laptop = Laptop(args)
    if args.command == 'state':
        return laptop.state()
    if args.command == 'push':
        return laptop.push()
    if args.command == 'doctor':
        print(laptop.r.ssh('cd /d %s && %s tools\\x4ls.py doctor' % (win(laptop.base, 'repo'), laptop.python), timeout=300, check=False).rstrip())
        return 0
    if args.command == 'stop':
        laptop.stop()
        return 0
    display = args.display
    if display is None:
        probe = laptop.probe()
        display = primary_display(probe['monitors']) if probe else 0
        log('display there: %s (the primary monitor)' % (display or 'none named'))
    if args.command in ('perf', 'play') and args.lanes == LANES:
        args.lanes = laptop.free_lanes(args.lanes)   # the default only: lanes named by the caller are used as given
    if args.command == 'x4ls':
        env = {'X4LS_FIRST_PROFILE': str(first_profile_for(args.profiles))}
        for item in args.env:
            key, sep, value = item.partition('=')
            if not sep or not key.startswith('X4LS_'):
                raise SystemExit('--env takes X4LS_NAME=VALUE, not %r' % item)
            env[key] = value
        return laptop.job('x4ls', list(args.extra), args.clients, 'x4ls-%s' % args.extra[0], env=env)
    if args.command == 'vanilla':
        view = args.view or 'C:\\x4ls-lanes-vanilla-%s\\c1' % time.strftime('%Y%m%d-%H%M%S')
        extra = {'snapshot': args.snapshot, 'profile': args.profile, 'view': view, 'minutes': args.minutes, 'settle_s': args.settle_s,
                 'load': args.load, 'interactive_s': args.interactive_s, 'size': args.size, 'seed': args.seed, 'marks': [view],
                 'reuse_profile': args.reuse_profile}
        return laptop.job('vanilla', [], 1, 'vanilla', extra=extra)
    if args.command == 'perf':
        names = [line.strip() for line in laptop.r.ps('Get-ChildItem -LiteralPath %s -Name' % ps_literal(win(laptop.base, 'save'))).splitlines() if line.strip()]
        save_file = args.save_file or pick_save(names)
        first = first_profile_for(args.profiles, args.solo)
        session = 'session.json' if 'session.json' in names else None
        recipe = 'overlay' if 'overlay' in names else None
        argv = perf_argv(laptop.base, win(laptop.base, 'dll', 'x4lan_gate_64.dll'), save_file, args.minutes, first, args.lanes, display,
                         solo=args.solo, tag=args.tag, keep_logs=True, size=args.size, session=session, recipe=recipe, extra=args.extra)
        clients = 1 if args.solo else 2
        return laptop.job('release_check', argv, clients, 'perf-%s' % ('s%d' % args.solo if args.solo else 'pair'),
                          extra={'plan': args.plan})
    first = first_profile_for(args.profiles, args.solo)
    argv = play_argv(args.overlay, args.snapshot, args.lanes, display, solo=args.solo, clients=args.clients, size=args.size, extra=args.extra)
    return laptop.job('x4ls', argv, 1 if args.solo else args.clients, 'play-%s' % ('s%d' % args.solo if args.solo else '%dc' % args.clients),
                      env={'X4LS_FIRST_PROFILE': str(first)})


if __name__ == '__main__':
    sys.exit(main())
