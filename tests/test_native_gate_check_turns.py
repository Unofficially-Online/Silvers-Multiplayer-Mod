"""The gate's check turns (native_gate_check_turns): the probe hands a config's value to the gate and nothing without one
(LuaJIT, mock gate: synthetic). The turns themselves: src/native/engine/core/tests/test_gate.c test_check_turns."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_gravidar_watch as watch

BASE = watch.HARNESS.replace("native_gate_gravidar_watch={'000000000009fb3b','000000000009f121'}}", 'native_gate_status_stride=1}')
MOCK = 'turn_calls=0;gate.check_turns=function(n) turn_calls=turn_calls+1;turn_n=n;return turn_native or 1 end'


def lua(config=''):
    runtime = LuaRuntime(unpack_returned_tuples=True)
    runtime.execute(BASE)
    runtime.execute(MOCK)
    runtime.execute(config)
    return runtime


def logs(runtime):
    return list(runtime.globals().logs.values())


def run(runtime):
    runtime.execute(watch.PROBE)
    runtime.execute('pcall(update);state.issued=1;pcall(update);pcall(update)')


class CheckTurnsTest(unittest.TestCase):
    def test_absent_leaves_the_gates_own_value(self):
        runtime = lua()
        run(runtime)
        self.assertEqual((runtime.globals().turn_calls, runtime.globals().boots), (0, 1))

    def test_a_value_is_handed_over(self):
        for n in (1, 16, 64):
            runtime = lua('X4LAN_CONFIG.native_gate_check_turns=%d' % n)
            run(runtime)
            self.assertEqual((runtime.globals().turn_calls, runtime.globals().turn_n, runtime.globals().boots), (1, n, 1))
            self.assertTrue(any('CHECK_TURNS_ARMED n=%d' % n in line for line in logs(runtime)))

    def test_a_wrong_value_or_a_refusal_starts_nothing(self):
        for config in ('=0', '=65', '=1.5', '=true', '=8;turn_native=0', '=8;gate.check_turns=nil'):
            runtime = lua('X4LAN_CONFIG.native_gate_check_turns' + config)
            run(runtime)
            self.assertEqual(runtime.globals().boots, 0, config)
            self.assertFalse(any('CHECK_TURNS_ARMED' in line for line in logs(runtime)), config)
            self.assertTrue(any('check_turns' in line for line in logs(runtime)), config)


if __name__ == '__main__':
    unittest.main()
