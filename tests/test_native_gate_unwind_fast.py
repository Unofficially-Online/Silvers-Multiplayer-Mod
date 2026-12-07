"""The kept unwinds of the gate's stack walks (native_gate_unwind_fast): probe arming, refusals and the status row
(LuaJIT, mock gate: synthetic). The recipes themselves are covered by src/native/engine/test_lockstep_unwind.h (real walks
of the test program's own stack through stubs); no X4 is involved here."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_gravidar_watch as watch

BASE = watch.HARNESS.replace("native_gate_gravidar_watch={'000000000009fb3b','000000000009f121'}}", 'native_gate_status_stride=1}')
MOCKS = '''
  fast_calls=0
  gate.unwind_fast=function(...) assert(select('#',...)==1);fast_mode=...;fast_calls=fast_calls+1;return fast_native or 1 end
  gate.unwind_status=function() return 'entries=3 captures=9 crossed=4 odd=0 faults=0 frameless=0 why=- fast='..(fast_mode or 1)..
    ' hits=40 misses=7 learned=7 verified=1 fast_failures='..(fast_bad or 0) end
'''


def lua(config=''):
    runtime = LuaRuntime(unpack_returned_tuples=True)
    runtime.execute(BASE)
    runtime.execute(MOCKS)
    runtime.execute(config)
    runtime.execute('state.boot_phase=3;is_menu=false')
    return runtime


def logs(runtime):
    return list(runtime.globals().logs.values())


class ProbeTests(unittest.TestCase):
    def test_the_gates_own_value_stays_and_the_status_is_written(self):
        self.assertIn('native_gate_status_stride=1', BASE)
        runtime = lua()
        runtime.execute(watch.PROBE)
        runtime.execute('update();state.issued=1;update();update()')
        self.assertEqual(runtime.globals().fast_calls, 0)   # no key: the gate's own mode (on, every 256th walk compared)
        self.assertTrue(any('UNWIND tick=1 entries=3' in line and 'fast_failures=0' in line for line in logs(runtime)), logs(runtime)[-12:])
        self.assertFalse(any('ERROR' in line for line in logs(runtime)))

    def test_off_and_verify_reach_the_gate(self):
        for config, mode in (('X4LAN_CONFIG.native_gate_unwind_fast=false', 0), ("X4LAN_CONFIG.native_gate_unwind_fast='verify'", 2),
                             ('X4LAN_CONFIG.native_gate_unwind_fast=true', 1)):
            runtime = lua(config)
            runtime.execute(watch.PROBE)
            runtime.execute('update();state.issued=1;update();update()')
            self.assertEqual((runtime.globals().fast_calls, runtime.globals().fast_mode), (1, mode), config)
            self.assertTrue(any('UNWIND_FAST_ARMED mode=' in line for line in logs(runtime)))

    def test_a_refusal_or_another_value_fails(self):
        for config in ('X4LAN_CONFIG.native_gate_unwind_fast=true;fast_native=0', "X4LAN_CONFIG.native_gate_unwind_fast='on'",
                       'X4LAN_CONFIG.native_gate_unwind_fast=true;gate.unwind_fast=nil'):
            runtime = lua(config)
            runtime.execute(watch.PROBE)
            runtime.execute('update();state.issued=1;update();update()')
            self.assertTrue(any('unwind fast refused' in line for line in logs(runtime)), config)

    def test_an_older_gate_without_the_method_writes_no_row(self):
        runtime = lua('gate.unwind_fast=nil')
        runtime.execute(watch.PROBE)
        runtime.execute('update();state.issued=1;update();update()')
        self.assertFalse(any('UNWIND tick=' in line for line in logs(runtime)))


if __name__ == '__main__':
    unittest.main()
