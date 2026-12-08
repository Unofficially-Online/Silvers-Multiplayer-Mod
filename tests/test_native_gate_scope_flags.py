"""The frame thread's scope flags (native_gate_scope_flags): the probe's arming, a refusal, the status row and its degraded
counter (LuaJIT, mock gate: synthetic). The entries, the counts and the questions themselves are covered by
src/native/engine/core/tests/test_scope_flags.h on a mapped copy of X4.exe; no X4 runs here."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_gravidar_watch as watch

BASE = watch.HARNESS.replace("native_gate_gravidar_watch={'000000000009fb3b','000000000009f121'}}", 'native_gate_status_stride=1}')
MOCKS = '''
  flag_calls=0
  gate.scope_flags=function(...) assert(select('#',...)==1);flag_mode=...;flag_calls=flag_calls+1;return flag_native or 1 end
  gate.scope_flags_status=function() return 'installed='..((flag_native or 1)==1 and 1 or 0)..' mode='..(flag_mode==2 and 'verify' or 'on')..
    ' ready=1 intact=1 stage='..(flag_stage or 'ready')..' camera=3/0 cache=900/0 render=60/0 view=5000/4990/19 cache_q=4000/3600/14 failures='..
    (flag_bad or 0)..' last=0:0/0@0 busy=0 top=1 restored=0' end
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


def run(runtime):
    runtime.execute(watch.PROBE)
    runtime.execute('update();state.issued=1;update();update()')


class ProbeTests(unittest.TestCase):
    def test_without_the_key_nothing_is_armed(self):
        runtime = lua()
        run(runtime)
        self.assertEqual(runtime.globals().flag_calls, 0)
        self.assertFalse(any('SCOPE_FLAGS' in line for line in logs(runtime)))

    def test_on_and_verify_reach_the_gate_and_the_status_is_written(self):
        for config, mode in (('X4LAN_CONFIG.native_gate_scope_flags=true', 1), ("X4LAN_CONFIG.native_gate_scope_flags='verify'", 2),
                             ("X4LAN_CONFIG.native_gate_scope_flags='active'", 5), ("X4LAN_CONFIG.native_gate_scope_flags='active_verify'", 6)):
            runtime = lua(config)
            run(runtime)
            self.assertEqual((runtime.globals().flag_calls, runtime.globals().flag_mode), (1, mode), config)
            lines = logs(runtime)
            self.assertTrue(any('SCOPE_FLAGS_ARMED mode=' in line and ' ok=true installed=1' in line for line in lines), config)
            self.assertTrue(any('SCOPE_FLAGS tick=1 installed=1' in line and 'failures=0' in line for line in lines), lines[-12:])
            self.assertFalse(any('ERROR' in line for line in lines), config)

    def test_false_leaves_the_entries_alone(self):
        runtime = lua('X4LAN_CONFIG.native_gate_scope_flags=false')
        run(runtime)
        self.assertEqual(runtime.globals().flag_calls, 0)
        self.assertFalse(any('SCOPE_FLAGS' in line for line in logs(runtime)))

    def test_a_refusal_at_the_default_is_an_error_row_and_the_session_goes_on(self):
        runtime = lua("X4LAN_CONFIG.native_gate_scope_flags=true;flag_native=0;flag_stage='pins'")
        run(runtime)
        lines = logs(runtime)
        self.assertTrue(any('ERROR SCOPE_FLAGS_REFUSED installed=0' in line and 'stage=pins' in line for line in lines), lines[-12:])
        self.assertFalse(any('scope flags refused' in line for line in lines))        # no failed assert: the walks answer
        self.assertFalse(any('SCOPE_FLAGS tick=' in line for line in lines))           # and no status row of a module that is not in

    def test_verify_refused_or_another_value_fails(self):
        for config, text in (("X4LAN_CONFIG.native_gate_scope_flags='verify';flag_native=0", 'scope flags refused'),
                             ("X4LAN_CONFIG.native_gate_scope_flags='on'", 'native_gate_scope_flags is true, false or verify'),
                             ("X4LAN_CONFIG.native_gate_scope_flags='verify';gate.scope_flags=nil", 'scope flags unavailable')):
            runtime = lua(config)
            run(runtime)
            self.assertTrue(any(text in line for line in logs(runtime)), config)

    def test_a_gate_without_the_method_keeps_its_walks(self):
        runtime = lua('X4LAN_CONFIG.native_gate_scope_flags=true;gate.scope_flags=nil')
        run(runtime)
        self.assertFalse(any('SCOPE_FLAGS' in line or 'scope flags' in line for line in logs(runtime)))

    def test_a_difference_is_a_degraded_row(self):
        """The session's watcher (native_gate_defaults.lua) takes the row's failures= as a degraded counter."""
        import test_native_gate_defaults as defaults
        lua_state = defaults.lua_session()
        lua_state.execute('W=X4LAN_NATIVE_GATE_DEFAULTS.watcher()')
        row = ('installed=1 mode=%s ready=1 intact=1 stage=%s camera=3/0 cache=900/0 render=60/0 view=5000/4990/19 cache_q=4000/3600/14 '
               'failures=%d last=%s busy=0 top=1 restored=0')
        watch_line = lua_state.eval('function(tick,text) return #W.line("SCOPE_FLAGS",tick,text) end')
        self.assertEqual(watch_line(60, row % ('on', 'ready', 0, '0:0/0@0')), 0)
        self.assertEqual(watch_line(120, row % ('walk', 'difference', 1, '1:1/0@77')), 1)
        self.assertEqual(watch_line(180, row % ('walk', 'difference', 1, '1:1/0@77')), 0)      # once per rise
        rows = [line for line in lua_state.globals().logs.values() if 'DEGRADED' in line]
        self.assertTrue(any('status=SCOPE_FLAGS failures=1 (+1) tick=120' in line for line in rows), rows)


if __name__ == '__main__':
    unittest.main()
