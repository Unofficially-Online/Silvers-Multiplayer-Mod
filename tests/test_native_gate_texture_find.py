"""The UI's texture search (native_gate_texture_find): the probe's arming, a refusal and the status row (LuaJIT, mock
gate: synthetic). The stubs are covered by src/native/engine/presentation/render/tests/test_texture_find.h; no X4 runs here."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_scope_flags as flags

MOCKS = '''
  find_calls=0
  gate.texture_find=function(...) assert(select('#',...)==0);find_calls=find_calls+1;return find_native or 1 end
  gate.texture_find_status=function() return 'installed='..(find_native or 1)..' intact=1 stage=armed spared=900 signalled=2 failures=0' end
'''


class ProbeTests(unittest.TestCase):
    def test_off(self):
        for config in ('', 'X4LAN_CONFIG.native_gate_texture_find=false'):
            runtime = flags.lua(MOCKS + config)
            flags.run(runtime)
            self.assertEqual(runtime.globals().find_calls, 0)
            self.assertFalse(any('TEXTURE_FIND' in line for line in flags.logs(runtime)))

    def test_on(self):
        runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_texture_find=true')
        flags.run(runtime)
        lines = flags.logs(runtime)
        self.assertEqual(runtime.globals().find_calls, 1)
        self.assertTrue(any('TEXTURE_FIND_ARMED ok=true' in line for line in lines))
        self.assertTrue(any('TEXTURE_FIND tick=1 installed=1' in line for line in lines), lines[-12:])
        self.assertFalse(any('ERROR' in line for line in lines))

    def test_a_refusal_is_an_error_row_and_the_session_goes_on(self):
        for config in ('find_native=0', 'gate.texture_find=nil'):
            runtime = flags.lua(MOCKS + 'X4LAN_CONFIG.native_gate_texture_find=true;' + config)
            flags.run(runtime)
            lines = flags.logs(runtime)
            self.assertEqual(sum('ERROR TEXTURE_FIND_REFUSED' in line for line in lines), 1, config)
            self.assertFalse(any('TEXTURE_FIND tick=' in line for line in lines), config)


if __name__ == '__main__':
    unittest.main()
