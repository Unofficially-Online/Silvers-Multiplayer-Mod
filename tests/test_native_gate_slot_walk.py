"""Exercise the opt-in UI speed query in a mocked LuaJIT frame."""
from pathlib import Path
import unittest

from lupa.luajit21 import LuaRuntime


PROBE = Path(__file__).resolve().parents[1] / 'tools/dev/native_gate_probe.lua'


class SpeedQueryTests(unittest.TestCase):
    def test_only_the_selected_client_in_the_tick_window(self):
        lua = LuaRuntime()
        code = PROBE.read_text(encoding='utf-8')
        head = code.index('function ticklog.test_ui_speeds(tick)')
        lua.execute("""
            cfg={slot='p2'}
            calls,rows=0,{}
            ticklog={write=function(row) rows[#rows+1]=row end}
            gate={pilot_ship=function(slot) assert(slot==2) return 700 end}
            ConvertStringTo64Bit=tonumber
            ffi={C={GetDefensibleSpeeds=function(id) assert(id==700) calls=calls+1 end}}
        """)
        lua.execute(code[head:code.index('\nend\n', head)+4])
        run = lua.globals().ticklog.test_ui_speeds
        run(10)
        lua.execute('cfg.native_gate_test_ui_speeds={slot=1,from=10,to=11,per=8}')
        run(10)
        lua.execute('cfg.native_gate_test_ui_speeds.slot=2')
        run(9)
        self.assertEqual(lua.globals().calls, 0)
        run(10)
        self.assertEqual(lua.globals().calls, 8)
        self.assertEqual(lua.globals().rows[1], 'TEST_UI_SPEEDS slot=2 tick=10 ok=true')
        lua.execute('cfg.native_gate_test_ui_speeds.per=1000')
        run(11)
        run(12)
        self.assertEqual(lua.globals().calls, 72)
        self.assertEqual(len(lua.globals().rows), 1)
        lua.execute('gate.pilot_ship=nil')
        run(11)
        self.assertIn('slot ship unresolved', lua.globals().rows[2])
        report = code.index('stages.step_report=function(')
        frame = code.index('local function frame()')
        self.assertEqual(code[report:frame].count(' ticklog.test_ui_speeds(tick)'), 1)
        self.assertIn(' stages.step_report(s,tick,input_state,pilot_receipt)', code[frame:code.index('\nend\n', frame)])


if __name__ == '__main__':
    unittest.main()
