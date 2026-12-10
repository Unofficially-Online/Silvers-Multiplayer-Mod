"""native_gate_ctl_flip_script (tools/dev/native_gate_probe.lua ticklog.ctl_flip): the client of the named slot calls
gate.pilot_ctl_flip at the named tick only, with the asked value; the others do nothing. Synthetic: no X4, no gate."""
from pathlib import Path
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]


def ctl_flip_lua(slot, script):
    text = (ROOT / 'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
    at = text.index('function ticklog.ctl_flip(tick)')
    body = text[at:text.index('\nend\n', at) + 5]
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.execute("ticklog={};rows={};calls={};active=0\n"
                "function log(row) rows[#rows+1]=row end\n"
                "gate={pilot_ctl_flip=function(v) calls[#calls+1]=v==nil and 'none' or v;"
                " if v==nil then active=1-active else active=v end;return active end,"
                " ctl_setpoint_status=function() return 'mode=observe changed=1' end}\n"
                f"cfg={{slot='p{slot}',native_gate_ctl_flip_script={script}}}\n" + body)
    return lua


class CtlFlipScript(unittest.TestCase):
    SCRIPT = '{{1,220,1},{2,221},{1,230,0}}'

    def run_ticks(self, slot, ticks=range(215, 235)):
        lua = ctl_flip_lua(slot, self.SCRIPT)
        for tick in ticks:
            lua.execute(f'ticklog.ctl_flip({tick})')
        g = lua.globals()
        return list(g.calls.values()), list(g.rows.values())

    def test_slot_1_flips_on_then_off_at_its_ticks(self):
        calls, rows = self.run_ticks(1)
        self.assertEqual(calls, [1, 0])
        self.assertEqual(rows[0], 'CTL_FLIP tick=220 slot=1 asked=1 now=1 mode=observe changed=1')
        self.assertTrue(rows[1].startswith('CTL_FLIP tick=230 slot=1 asked=0 now=0 '))

    def test_slot_2_flips_to_the_other_value_once(self):
        calls, rows = self.run_ticks(2)
        self.assertEqual(calls, ['none'])
        self.assertTrue(rows[0].startswith('CTL_FLIP tick=221 slot=2 asked=nil now=1 '))

    def test_another_slot_does_nothing(self):
        self.assertEqual(self.run_ticks(3), ([], []))

    def test_a_bad_value_is_refused(self):
        lua = ctl_flip_lua(1, '{{1,220,2}}')
        with self.assertRaises(Exception):
            lua.execute('ticklog.ctl_flip(220)')


if __name__ == '__main__':
    unittest.main()
