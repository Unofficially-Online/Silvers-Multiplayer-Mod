"""native_gate_crowd_watch (diagnostics/watches/crowd_watch.h, a diagnostic): probe arming, refusals, the CROWD_WATCH row, the option
checker and the session defaults' entry. The watch itself is tested in C (diagnostics/watches/tests/test_crowd_watch.h, on owned memory laid
out as X4's); nothing here runs X4."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_gate_defaults as defaults   # noqa: E402

options = frames.options
ROW = 'on=1 why=- samples=7 figure=7 walking=3 ctl=2ad0e30 attention=11 index=1 body=1 helper=3 active=3 target=3 state=2 time=2 agent=2 span=64..67 nav=66a43 torn=0'
MOCKS = '''
  local gate=package.loadlib('gate')()
  gate.crowd_watch=function(on) order[#order+1]='crowd:'..on;return crowd_refused and 0 or 1 end
  gate.crowd_watch_status=function() return '%s' end
''' % ROW


class CrowdWatchProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def logs(self):
        return [line for call in self.lua.globals().logs.values() for line in call.split('\n')]

    def order(self):
        return list(self.lua.globals().order.values())

    def test_absent_the_gate_is_not_asked(self):
        self.start("\ngate.crowd_watch=function() error('not configured') end")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertFalse(any('CROWD_WATCH' in line for line in self.logs()))

    def test_the_option_arms_the_watch_before_the_boot(self):
        self.start('X4LAN_CONFIG.native_gate_crowd_watch=true')
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertIn('crowd:1', self.order())
        self.assertLess(self.order().index('crowd:1'), self.order().index('boot'))
        self.assertTrue(any(line.endswith('CROWD_WATCH_ARMED') for line in self.logs()))

    def test_a_refusal_or_an_older_gate_never_starts(self):
        for extra in ('X4LAN_CONFIG.native_gate_crowd_watch=true;crowd_refused=true',
                      'X4LAN_CONFIG.native_gate_crowd_watch=true\ngate.crowd_watch=nil'):
            self.setUp()
            self.start(extra)
            self.assertEqual(self.lua.globals().loads, 0, extra)
            self.assertNotIn('boot', self.order(), extra)
            self.assertTrue(any('REFUSED crowd_watch' in line for line in self.logs()), extra)

    def test_a_bad_value_fails_before_the_gate_hears_of_it(self):
        self.start("X4LAN_CONFIG.native_gate_crowd_watch='on'")
        self.assertEqual(self.lua.globals().boots, 0)
        self.assertFalse(any(step.startswith('crowd:') for step in self.order()))
        self.assertTrue(any('ERROR' in line and 'native_gate_crowd_watch' in line for line in self.logs()))


class CrowdWatchRowTests(unittest.TestCase):
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_the_row_is_written_at_the_status_ticks_with_the_option_only(self):
        mock = "\ngate.crowd_watch=function() return 1 end\ngate.crowd_watch_status=function() return '%s' end" % ROW
        self.run_ticks(4, self.MODULES+'X4LAN_CONFIG.native_gate_crowd_watch=true'+mock)
        rows = [line for line in self.lines() if 'GATE CROWD_WATCH tick=' in line]
        self.assertTrue(rows)
        self.assertTrue(all(line.endswith(ROW) for line in rows), rows[:1])
        self.setUp()
        self.run_ticks(4, self.MODULES+mock)
        self.assertFalse([line for line in self.lines() if 'CROWD_WATCH' in line])


class CrowdWatchOptionTests(unittest.TestCase):
    BASE = frames.RenderFpsOptionTests.BASE

    def test_the_checker_takes_true_only(self):
        def failures(text):
            return [f for f in options.check(text)[1] if 'crowd_watch' in f['rule']]
        for good in ('X4LAN_CONFIG.native_gate_crowd_watch = true\n', 'X4LAN_CONFIG.native_gate_crowd_watch = false\n', ''):
            self.assertEqual(failures(self.BASE+good), [], good)
        self.assertEqual(len(failures(self.BASE+"X4LAN_CONFIG.native_gate_crowd_watch = 'on'\n")), 1)

    def test_it_is_a_diagnostic_never_a_session_default(self):
        self.assertIn('native_gate_crowd_watch', defaults.DIAGNOSTIC_KEYS)
        self.assertNotIn('native_gate_crowd_watch', defaults.ON_KEYS)


if __name__ == '__main__':
    unittest.main()
