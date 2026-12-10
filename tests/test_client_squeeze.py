"""client_squeeze.py --hang: one exact suspension of a process's main thread (the live recipe of stall-1: a long step
while the process and its other threads live). A Python child stands in for X4; Windows only."""
from pathlib import Path
import subprocess
import sys
import time
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))

CHILD = ('import sys, threading, time\n'
         'def beat():\n'
         '    while True:\n'
         '        print("other", time.time(), flush=True); time.sleep(0.05)\n'
         'threading.Thread(target=beat, daemon=True).start()\n'
         'end = time.time() + 6\n'
         'while time.time() < end:\n'
         '    print("main", time.time(), flush=True); time.sleep(0.05)\n')


@unittest.skipUnless(sys.platform == 'win32', 'Windows thread suspension')
class HangTests(unittest.TestCase):
    def test_the_main_thread_stands_still_for_the_time_the_others_go_on(self):
        import client_squeeze
        child = subprocess.Popen([sys.executable, '-c', CHILD], stdout=subprocess.PIPE, text=True)
        try:
            time.sleep(0.8)
            client_squeeze.hang(child.pid, types.SimpleNamespace(when='', after=0.0, hang=1500))
            out, _ = child.communicate(timeout=20)
        finally:
            if child.poll() is None:
                child.kill()
        rows = [line.split() for line in out.splitlines() if line]
        gaps = {kind: max(b-a for a, b in zip(times, times[1:]))
                for kind in ('main', 'other') for times in [[float(t) for k, t in rows if k == kind]]}
        self.assertGreaterEqual(gaps['main'], 1.4, gaps)   # held the whole time
        self.assertLess(gaps['main'], 3.0, gaps)           # and resumed
        self.assertLess(gaps['other'], 0.5, gaps)          # another thread of the same process went on

    def test_when_waits_for_the_text(self):
        import client_squeeze
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp)/'relay.log'
            log.write_text('NATIVE_GATE RELAY READY\n')
            self.assertFalse(client_squeeze.appeared(log, 'NATIVE_GATE PLAN', poll=0.01, limit=0.05))
            log.write_text('NATIVE_GATE RELAY READY\nNATIVE_GATE PLAN epoch=1 k=5\n')
            self.assertTrue(client_squeeze.appeared(log, 'NATIVE_GATE PLAN', poll=0.01, limit=1))


if __name__ == '__main__':
    unittest.main()
