"""The feature matrix's REAL INPUT driver (tools/dev/feature_matrix.py, cells of kind 'input'). It runs on the test PC in
the desktop session (a one-off scheduled task beside the run), next to that run's two X4 test clients, and turns request
rows of the scenario's chain into input into a client's WINDOW, as a player's mouse and keyboard would give it:

  a chain step named fmrq_wclick_<label>        a left click at the window's centre (the crosshair) by window messages
                                                (--machine main: a REAL click, SendInput, real_centre_click)
                                                (tools/dev/ui_window_input.py: X4's own window procedure and mouse update
                                                take it; no system cursor); with a foot_where row: only while on foot
  a chain step named fmrq_wm_<FX>_<FY>_<label>  a left click at that place of the window by window messages (0p62 = 0.62)
  a chain step named fmrq_key<D>_<label>        the number key D by the real keyboard (the window brought to the front:
                                                X4 reads number keys only by DirectInput, tools/dev/ui_clicks.py)

    python fm_input_driver.py --lanes C:\\x4ls-lanes-mx1 --profiles 45863,45864 --minutes 17 --log driver.log

The chain's rows are read from each client's own log (x4ls-c<k>.log in its profile folder). Every action is written
to --log with the client, the tick of the request and what Windows answered. For disposable test clients only.
"""
import argparse
import glob
import os
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ui_clicks           # noqa: E402
import ui_window_input     # noqa: E402

try:
    import psutil
except ImportError:        # the runner's venv has it
    psutil = None

ROW = re.compile(r'step=(fmrq_\S+) n=\d+ at=(\d+) ok=\w+ ?([^|]*)')


def pid_of(view):
    view = view.lower()
    for p in psutil.process_iter(['name', 'exe']):
        try:
            if (p.info['name'] or '').lower() == 'x4.exe' and (p.info['exe'] or '').lower().startswith(view):
                return p.pid
        except Exception:
            pass
    return None


def log_of(profile, k):
    homes = [os.path.expanduser('~\\Documents'), os.path.expanduser('~\\OneDrive\\Documents')]
    for home in homes:
        for path in glob.glob(os.path.join(home, 'Egosoft', 'X4', str(profile), 'x4ls-c%d.log' % k)):
            return Path(path)
    return None


def real_centre_click(pid):
    """The main PC's REAL left click at the crosshair (SendInput): the window to the front, the cursor set once onto the
    window's centre (no glide: on foot the mouse turns the view, and X4 keeps its cursor at the centre there), the press."""
    import ctypes
    hwnd = ui_clicks.window_of(pid)
    ok = ui_clicks.front(hwnd)
    x, y = ui_clicks.at(hwnd, 0.5, 0.5)
    ctypes.windll.user32.SetCursorPos(int(x), int(y))
    time.sleep(0.5)
    ui_clicks.press('left')
    return 'real click front=%s at=%d,%d' % (ok, x, y)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--lanes', required=True)
    p.add_argument('--profiles', required=True)
    p.add_argument('--minutes', type=float, default=17)
    p.add_argument('--log', required=True)
    p.add_argument('--machine', choices=('second', 'main'), default='second',
                   help="second: the second PC (console locked: window messages only, a real key = a RIG row); main: the main PC (SendInput)")
    a = p.parse_args()
    profiles = [int(x) for x in a.profiles.split(',')]
    out = open(a.log, 'a', encoding='utf-8', buffering=1)
    say = lambda text: out.write('%s %s\n' % (time.strftime('%H:%M:%S'), text))
    say('driver start machine=%s lanes=%s profiles=%s' % (a.machine, a.lanes, a.profiles))
    started = time.time()
    end = started + a.minutes * 60
    state = {}
    done = set()
    while time.time() < end:
        for k, profile in enumerate(profiles, 1):
            st = state.setdefault(k, {'pid': None, 'log': None, 'pos': 0})
            if not st['pid']:
                st['pid'] = pid_of(os.path.join(a.lanes, 'c%d' % k) + os.sep)
                if st['pid']:
                    say('client %d pid %d' % (k, st['pid']))
            if not st['log']:
                st['log'] = log_of(profile, k)
                if st['log'] and st['log'].stat().st_mtime < started + 5:
                    st['log'] = None          # an earlier run's log: wait for this run's X4 to write its own
                if st['log']:
                    st['pos'] = 0
                    say('client %d log %s' % (k, st['log']))
                continue
            try:
                with open(st['log'], 'rb') as f:
                    if os.fstat(f.fileno()).st_size < st['pos']:
                        st['pos'] = 0          # a new log in its place
                    f.seek(st['pos'])
                    data = f.read()
                    st['pos'] += len(data)
            except OSError:
                continue
            for line in data.decode('utf-8', 'replace').splitlines():
                if 'fmrq_' not in line:
                    continue
                for m in ROW.finditer(line):
                    name, at, text = m.group(1), m.group(2), m.group(3)
                    if (k, name, at) in done:
                        continue
                    done.add((k, name, at))
                    pid = st['pid']
                    if not pid:
                        say('client %d %s at=%s: no X4 pid' % (k, name, at))
                        continue
                    try:
                        parts = name.split('_')
                        if parts[1] == 'wclick':
                            if 'occupied=' in text and 'occupied=0 ' not in text + ' ':
                                say('client %d %s at=%s: seated already, no click (%s)' % (k, name, at, text[:80]))
                                continue
                            r = real_centre_click(pid) if a.machine == 'main' else ui_window_input.act(pid, ('click', 0.5, 0.5))
                        elif parts[1] == 'wm':
                            fx, fy = (float(v.replace('p', '.')) for v in parts[2:4])
                            r = ui_window_input.act(pid, ('click', fx, fy))
                        elif parts[1].startswith('key') and a.machine == 'second':
                            r = 'RIG no real key: the console session is locked (SendInput does not reach X4 here)'
                        elif parts[1].startswith('key'):
                            r = ui_clicks.key(pid, 0x30 + int(parts[1][3:]))
                        else:
                            r = 'unknown request'
                        say('client %d %s at=%s: %s' % (k, name, at, r))
                    except Exception as e:      # noqa: BLE001  (a failed input is a row, never a crash)
                        say('client %d %s at=%s: error %r' % (k, name, at, e))
        time.sleep(0.2)
    for st in state.values():
        if st.get('pid'):
            try:
                ui_window_input.release(st['pid'])
            except Exception:
                pass
    say('driver end')


if __name__ == '__main__':
    main()
