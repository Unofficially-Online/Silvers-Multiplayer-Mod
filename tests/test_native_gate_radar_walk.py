"""The radar scan's walk (native_gate_radar_walk): the probe's arming, a refusal and the status row (LuaJIT, mock
gate: synthetic). The walk is covered by src/native/engine/determinism/scripts/radar/tests/test_radar_walk.h; no X4 runs here."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_scope_flags as flags

MOCKS = '''
  walk_calls=0
  gate.radar_walk=function(...) walk_mode=...;assert(select('#',...)==1);walk_calls=walk_calls+1;return walk_native or 1 end
  gate.radar_walk_status=function() return 'installed='..(walk_native or 1)..' intact=1 mode=on stage=armed walks=9 bad=0 failures=0' end
'''


class ProbeTests(unittest.TestCase):
    def test_off(self):
        for config in ('', 'X4LAN_CONFIG.native_gate_radar_walk=false'):
            runtime = flags.lua(MOCKS + config)
            flags.run(runtime)
            self.assertEqual(runtime.globals().walk_calls, 0)
            self.assertFalse(any('RADAR_WALK' in line for line in flags.logs(runtime)))

    def test_on(self):
        runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_radar_walk=true')
        flags.run(runtime)
        lines = flags.logs(runtime)
        self.assertEqual(runtime.globals().walk_calls, 1)
        self.assertTrue(any('RADAR_WALK_ARMED ok=true' in line for line in lines))
        self.assertTrue(any('RADAR_WALK tick=1 installed=1' in line for line in lines), lines[-12:])
        self.assertFalse(any('ERROR' in line for line in lines))

    def test_check_mode(self):
        for mode, native in (('true', 1), ("'check'", 2), ("'lean'", 3), ("'lean_check'", 4)):
            runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_radar_walk=' + mode)
            flags.run(runtime)
            self.assertEqual(runtime.globals().walk_mode, native)

    def test_a_refusal_is_an_error_row_and_the_session_goes_on(self):
        for config in ('walk_native=0', 'gate.radar_walk=nil'):
            runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_radar_walk=true;' + config)
            flags.run(runtime)
            lines = flags.logs(runtime)
            self.assertEqual(sum('ERROR RADAR_WALK_REFUSED' in line for line in lines), 1, config)
            self.assertFalse(any('RADAR_WALK tick=' in line for line in lines), config)


WARM = '''
  warm_calls=0
  gate.radar_warm=function(...) assert(select('#',...)==0);warm_calls=warm_calls+1;return warm_native or 1 end
  gate.radar_warm_status=function() return 'installed='..(warm_native or 1)..' mode=on intact=1 stage=armed calls=9 failures=0' end
'''


class WarmTests(unittest.TestCase):
    """native_gate_radar_warm (radar_walk/c_kept_warm.h, covered by determinism/scripts/radar/tests/test_radar_warm.h): off unless set; on: armed once,
    the status row each status tick; a refusal is one ERROR row and the session goes on."""
    def test_off(self):
        for config in ('', 'X4LAN_CONFIG.native_gate_radar_warm=false'):
            runtime = flags.lua(MOCKS + WARM + config)
            flags.run(runtime)
            self.assertEqual(runtime.globals().warm_calls, 0)
            self.assertFalse(any('RADAR_WARM' in line for line in flags.logs(runtime)))

    def test_on(self):
        runtime = flags.lua(MOCKS + WARM + 'X4LAN_CONFIG.native_gate_radar_warm=true')
        flags.run(runtime)
        lines = flags.logs(runtime)
        self.assertEqual(runtime.globals().warm_calls, 1)
        self.assertTrue(any('RADAR_WARM_ARMED ok=true' in line for line in lines))
        self.assertTrue(any('RADAR_WARM tick=1 installed=1' in line for line in lines), lines[-12:])
        self.assertFalse(any('ERROR' in line for line in lines))

    def test_a_refusal_is_an_error_row(self):
        for config in ('warm_native=0', 'gate.radar_warm=nil'):
            runtime = flags.lua(MOCKS + WARM + 'X4LAN_CONFIG.native_gate_radar_warm=true;' + config)
            flags.run(runtime)
            lines = flags.logs(runtime)
            self.assertEqual(sum('ERROR RADAR_WARM_REFUSED' in line for line in lines), 1, config)
            self.assertFalse(any('RADAR_WARM tick=' in line for line in lines), config)


if __name__ == '__main__':
    unittest.main()
