"""X4's render and effect statistics of the test clients of one lanes folder, sampled from outside the process (read
only: ReadProcessMemory of the 75 words that diagnostics/census/render_stats.h names, at X4.exe's base + 0x6adfc68).

X4 counts these per frame: a reading inside the game (the probe's rp_look, at the UI's moment of the frame) mostly
finds them just cleared (live 2 Dec: every rp_look and REGION_CAMERA reading of run A was 0). Sampled from outside a
few hundred times a second, each sample sees the frame at some point of its drawing: the samples' mean and their
maximum per 30-tick bucket are measures of how much each client draws per frame (the maximum: about the whole frame).

    python tools/dev/render_stats_sampler.py --lanes C:/x4ls-lanes-rparity --runs DIR --out FILE [--minutes 45]

One JSON line per client and bucket of 30 relay ticks: run (the run folder's name), client, bucket, n, mean, max.
tools/dev/render_parity.py reads the file (report --samples FILE) and gives the spots their counters from it."""
import argparse
import ctypes
import json
import re
import struct
import sys
import threading
import time
from ctypes import wintypes
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / 'showcase'))

BLOCK, WORDS, BUCKET = 0x6adfc68, 75, 30


class Process:
    def __init__(self, pid):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k.OpenProcess.restype = wintypes.HANDLE
        self.k.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
        self.h = self.k.OpenProcess(0x0410, False, pid)        # PROCESS_QUERY_INFORMATION | PROCESS_VM_READ
        psapi = ctypes.WinDLL('psapi')
        mods, need = (wintypes.HMODULE * 1)(), wintypes.DWORD()
        self.base = None
        if self.h and psapi.EnumProcessModulesEx(self.h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3) and mods[0]:
            self.base = mods[0]
        self.buf, self.got = ctypes.create_string_buffer(4 * WORDS), ctypes.c_size_t()

    def read(self):
        if not self.base or not self.k.ReadProcessMemory(self.h, ctypes.c_void_p(self.base + BLOCK), self.buf, 4 * WORDS, ctypes.byref(self.got)):
            return None
        return struct.unpack('<%dI' % WORDS, self.buf.raw)


def relay_tick(run):
    try:
        with open(run / 'relay.log', 'rb') as f:
            f.seek(0, 2)
            f.seek(max(0, f.tell() - 4096))
            ticks = re.findall(rb'NATIVE_GATE tick=(\d+) ', f.read())
        return int(ticks[-1]) if ticks else None
    except OSError:
        return None


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--lanes', required=True)
    p.add_argument('--runs', required=True, help="the launcher's runs folder of the checkout that runs the session")
    p.add_argument('--out', required=True)
    p.add_argument('--minutes', type=float, default=45)
    p.add_argument('--stop', help='a file: the sampler ends when it exists')
    args = p.parse_args(argv)
    import windows
    state = {'clients': {}, 'run': None, 'tick': None}
    end = time.time() + args.minutes * 60

    def refresh():
        while time.time() < end:
            try:
                found = windows.lane_clients(args.lanes)
            except Exception:
                found = {}
            clients = {k: c for k, c in state['clients'].items() if found.get(k) == c[0]}
            for k, pid in found.items():
                if k not in clients:
                    clients[k] = (pid, Process(pid))
            state['clients'] = clients
            runs = sorted(Path(args.runs).glob('2*'))
            state['run'] = runs[-1] if runs else None
            time.sleep(2)

    def ticks():
        while time.time() < end:
            run = state['run']
            state['tick'] = relay_tick(run) if run else None
            time.sleep(0.1)
    for f in (refresh, ticks):
        threading.Thread(target=f, daemon=True).start()
    acc = {}
    out = open(args.out, 'a', encoding='utf-8')

    def flush(key):
        n, sums, maxes = acc.pop(key)
        out.write(json.dumps({'run': key[0], 'client': key[1], 'bucket': key[2], 'n': n,
                              'mean': [round(s / n, 2) for s in sums], 'max': list(maxes)}) + chr(10))
        out.flush()
    while time.time() < end and not (args.stop and Path(args.stop).exists()):
        tick, run = state['tick'], state['run']
        if tick is None or run is None:
            time.sleep(0.05)
            continue
        bucket = tick // BUCKET
        for k, (pid, proc) in list(state['clients'].items()):
            words = proc.read()
            if words is None:
                continue
            key = (run.name, k, bucket)
            if key not in acc:
                for old in [o for o in acc if o[0] == run.name and o[1] == k and o[2] != bucket]:
                    flush(old)
                acc[key] = [0, [0] * WORDS, [0] * WORDS]
            entry = acc[key]
            entry[0] += 1
            for i, w in enumerate(words):
                entry[1][i] += w
                if w > entry[2][i]:
                    entry[2][i] = w
        time.sleep(0.003)
    for key in list(acc):
        flush(key)
    out.close()


if __name__ == '__main__':
    main()
