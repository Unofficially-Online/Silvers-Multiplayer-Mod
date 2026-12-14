"""Watch X4 test windows fight for the top: read-only, nothing is moved, activated or changed.

    python tools/dev/winfight_watch.py --seconds 300 [--pids 123,456] [--every-ms 100] [--log out.txt]

Every --every-ms it samples the foreground window and every visible top-level window of an X4.exe process and every
launcher progress window (class X4OnlineProgress): its owner process, its WS_EX_TOPMOST flag and its place in the
z-order. It counts per process:
  raise   a watched window moved above another watched window it was below in the last sample
  theft   the foreground moved to a window of that process (from any other process)
  yield   the foreground moved from a window of that process to a window that is no X4's and no progress window's
  topmost the window's WS_EX_TOPMOST flag came on
The 13 Dec owner's report: "when testing multiple sessions the loading bars fight to get on top of the other window".
Without --pids every X4 and progress window counts; --pids limits the counts to those processes (the others are only
listed). Exit code 0; the summary is the last lines of the output.
"""
import argparse
import ctypes
from ctypes import wintypes as W
import os
import sys
import time

user32 = ctypes.WinDLL('user32', use_last_error=True)
kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
ENUMPROC = ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
user32.EnumWindows.argtypes = [ENUMPROC, W.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [W.HWND, ctypes.POINTER(W.DWORD)]
user32.IsWindowVisible.argtypes = [W.HWND]
user32.IsIconic.argtypes = [W.HWND]
user32.GetWindowLongW.argtypes = [W.HWND, ctypes.c_int]
user32.GetClassNameW.argtypes = [W.HWND, W.LPWSTR, ctypes.c_int]
user32.GetForegroundWindow.restype = W.HWND
kernel32.OpenProcess.restype = W.HANDLE
kernel32.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, ctypes.POINTER(W.DWORD)]
kernel32.CloseHandle.argtypes = [W.HANDLE]
WS_EX_TOPMOST = 0x8
PROGRESS_CLASS = 'X4OnlineProgress'

_images = {}


def image_of(pid):
    """The process's exe file name (lower case), '' when it cannot be read."""
    if pid in _images:
        return _images[pid]
    name = ''
    handle = kernel32.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
    if handle:
        buf = ctypes.create_unicode_buffer(1024)
        size = W.DWORD(1024)
        if kernel32.QueryFullProcessImageNameW(handle, 0, buf, ctypes.byref(size)):
            name = os.path.basename(buf.value).lower()
        kernel32.CloseHandle(handle)
    _images[pid] = name
    return name


def class_of(hwnd):
    buf = ctypes.create_unicode_buffer(128)
    user32.GetClassNameW(hwnd, buf, 128)
    return buf.value


def pid_of(hwnd):
    pid = W.DWORD()
    user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    return pid.value


def watched(hwnd):
    """('x4'|'bar', pid) for a window this tool watches, else None."""
    if not hwnd:
        return None
    pid = pid_of(hwnd)
    if class_of(hwnd) == PROGRESS_CLASS:
        return 'bar', pid
    if image_of(pid) == 'x4.exe':
        return 'x4', pid
    return None


def sample():
    """[(hwnd, kind, pid, topmost)] top to bottom, the foreground window."""
    found = []

    def each(hwnd, _):
        if user32.IsWindowVisible(hwnd) and not user32.IsIconic(hwnd):
            w = watched(hwnd)
            if w:
                found.append((hwnd, w[0], w[1], bool(user32.GetWindowLongW(hwnd, -20) & WS_EX_TOPMOST)))
        return True
    user32.EnumWindows(ENUMPROC(each), 0)
    return found, user32.GetForegroundWindow()


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('--seconds', type=float, default=120)
    p.add_argument('--every-ms', type=int, default=100)
    p.add_argument('--pids', default='', help='count only these processes (comma separated)')
    p.add_argument('--log', help='also write the event lines here')
    a = p.parse_args(argv)
    only = {int(x) for x in a.pids.split(',') if x.strip()}
    out = open(a.log, 'a', encoding='utf-8') if a.log else None

    def say(text):
        line = time.strftime('%H:%M:%S') + ' ' + text
        print(line, flush=True)
        if out:
            out.write(line + '\n')
            out.flush()

    counts = {}

    def bump(pid, what):
        if only and pid not in only:
            return
        counts.setdefault(pid, {'raise': 0, 'theft': 0, 'yield': 0, 'topmost': 0})[what] += 1

    last_order, last_top, last_fg = None, {}, None
    seen = {}
    end = time.time() + a.seconds
    samples = 0
    while time.time() < end:
        found, fg = sample()
        samples += 1
        order = [h for h, _, _, _ in found]
        for h, kind, pid, top in found:
            if h not in seen:
                seen[h] = (kind, pid)
                say(f'window {h:#x} {kind} pid {pid} appears (topmost={top})')
            if top and last_top.get(h) is False:
                bump(pid, 'topmost')
                say(f'topmost on: {kind} pid {pid}')
            last_top[h] = top
        if last_order is not None:
            before = {h: i for i, h in enumerate(last_order)}
            common = [h for h in order if h in before]
            for i, h in enumerate(common):   # h now above a window it was below
                passed = [g for g in common[i + 1:] if before[g] < before[h]]
                if passed:
                    kind, pid = seen[h]
                    bump(pid, 'raise')
                    say(f'raise: {kind} pid {pid} above ' + ', '.join(f'{seen[g][0]} pid {seen[g][1]}' for g in passed))
        fg_w = watched(fg)
        if fg != last_fg and last_fg is not None:
            last_w = watched(last_fg)
            fg_pid, last_pid = pid_of(fg) if fg else 0, pid_of(last_fg)
            if fg_w and fg_pid != last_pid:
                bump(fg_pid, 'theft')
                say(f'theft: foreground to {fg_w[0]} pid {fg_pid} (from pid {last_pid} {image_of(last_pid) or "?"})')
            elif last_w and not fg_w and fg:
                bump(last_pid, 'yield')
                say(f'yield: foreground from {last_w[0]} pid {last_pid} to pid {fg_pid} {image_of(fg_pid) or "?"}')
        last_order, last_fg = order, fg
        time.sleep(a.every_ms / 1000.0)
    say(f'SUMMARY {samples} samples over {a.seconds:.0f} s')
    for pid in sorted(counts):
        c = counts[pid]
        say(f'SUMMARY pid {pid}: raise {c["raise"]}, theft {c["theft"]}, yield {c["yield"]}, topmost {c["topmost"]}')
    total = {k: sum(c[k] for c in counts.values()) for k in ('raise', 'theft', 'yield', 'topmost')}
    say('SUMMARY total: ' + ', '.join(f'{k} {v}' for k, v in total.items()))
    return 0


if __name__ == '__main__':
    sys.exit(main())
