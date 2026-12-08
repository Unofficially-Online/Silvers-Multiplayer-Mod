"""The mass traffic locks' signal (native_gate_traffic_signal): the probe's arming, a refusal and the status row (LuaJIT, mock
gate: synthetic). The calls and the lock are covered by src/native/engine/determinism/threads/tests/test_traffic_signal.h; no X4 runs here."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_scope_flags as flags

MOCKS = '''
  signal_calls=0
  gate.traffic_signal=function(...) assert(select('#',...)==0);signal_calls=signal_calls+1;return signal_native or 1 end
  gate.traffic_signal_status=function() return 'installed='..(signal_native or 1)..' intact=1 stage=armed spared=900 signalled=2 failures=0' end
'''


class ProbeTests(unittest.TestCase):
    def test_off(self):
        for config in ('', 'X4LAN_CONFIG.native_gate_traffic_signal=false'):
            runtime = flags.lua(MOCKS + config)
            flags.run(runtime)
            self.assertEqual(runtime.globals().signal_calls, 0)
            self.assertFalse(any('TRAFFIC_SIGNAL' in line for line in flags.logs(runtime)))

    def test_on(self):
        runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_traffic_signal=true')
        flags.run(runtime)
        lines = flags.logs(runtime)
        self.assertEqual(runtime.globals().signal_calls, 1)
        self.assertTrue(any('TRAFFIC_SIGNAL_ARMED ok=true' in line for line in lines))
        self.assertTrue(any('TRAFFIC_SIGNAL tick=1 installed=1' in line for line in lines), lines[-12:])
        self.assertFalse(any('ERROR' in line for line in lines))

    def test_a_refusal_is_an_error_row_and_the_session_goes_on(self):
        for config in ('signal_native=0', 'gate.traffic_signal=nil'):
            runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_traffic_signal=true;' + config)
            flags.run(runtime)
            lines = flags.logs(runtime)
            self.assertEqual(sum('ERROR TRAFFIC_SIGNAL_REFUSED' in line for line in lines), 1, config)
            self.assertFalse(any('TRAFFIC_SIGNAL tick=' in line for line in lines), config)


if __name__ == '__main__':
    unittest.main()
