"""The probe's frame as named stages (native_gate_probe.lua, stages before frame()): the arming stages run in the order
stages.ARM names, each once, and every gate arming comes after what it needs (stages.NEEDS: gate.<key> after every
gate.<need>; 9 Dec 2026 a build shipped with gate.ui_codes armed before the UI replay's hooks and no session started).
Synthetic: the probe on the defaults test's gate mock (every arming granted), wrapped to record the calls; no X4."""
from pathlib import Path
import re
import sys
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT/'tools/dev'
sys.path.insert(0, str(ROOT/'tests'))
import test_native_gate_defaults as D  # noqa: E402  (its gate mock, session and UI files)

PROBE = (DEV/'native_gate_probe.lua').read_text(encoding='utf-8')
STEPS = ('step_poll', 'step_stop', 'step_load', 'step_tick', 'step_rows', 'step_report')
SNAPSHOT = ",native_gate_snapshot_sha=string.rep('a',64)"
# Records every gate call by name, and each stage as it starts. A method answers nil after 40 calls (poll excepted): the
# mock grants every row too, and a drain reads rows until there is none.
RECORD = '''
  calls={};counts={};BOOT=0
  local inner=gate
  inner.view_points_max=function() return 8 end
  inner.pilot_slots_max=function() return 8 end
  local ffi=require('ffi');ffi.sizeof=function() return 0 end
  setmetatable(state,{__index=function(t,k) if k=='rng_schema' then return X4LAN_CONFIG.native_gate_rng_schema end end})
  gate=setmetatable({},{__index=function(t,k)
    local f=inner[k]
    if type(f)~='function' then return f end
    return function(...)
      counts[k]=(counts[k] or 0)+1
      if counts[k]>40 and k~='poll' then return nil end
      calls[#calls+1]=k;return f(...) end end})
  X4LAN_UI_FACTION={check_layouts=function() return true,{} end}
'''
WRAP = '''
  for _,name in ipairs(X4LAN_PROBE_STAGES.ARM) do
    local f=X4LAN_PROBE_STAGES[name]
    X4LAN_PROBE_STAGES[name]=function(...) calls[#calls+1]='STAGE '..name;return f(...) end
  end
'''


def needs_broken(calls, needs):
    """Every (key, need) where gate.<key> was called before any call of gate.<need>."""
    first = {}
    for i, name in enumerate(calls):
        first.setdefault(name, i)
    return [(key, need) for key, wanted in needs.items() if key in first
            for need in wanted if first.get(need, len(calls)) > first[key]]


class StageTests(unittest.TestCase):
    def arm(self, extra):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute('X4LAN_CONFIG=' + D.SESSION_LUA % (SNAPSHOT + extra))
        lua.execute(D.PROBE_HARNESS)
        for name in D.UI_FILES:
            lua.execute((DEV/name).read_text(encoding='utf-8'))
        lua.execute(RECORD)
        lua.execute(PROBE)
        lua.execute(WRAP)
        lua.execute('update()')
        calls = [str(c) for c in D.items(lua.globals().calls)]
        logs = D.items(lua.globals().logs)
        stages = lua.globals().X4LAN_PROBE_STAGES
        needs = {k: list(v.values()) for k, v in stages.NEEDS.items()}
        return calls, logs, list(stages.ARM.values()), needs

    def test_the_arming_stages_run_once_each_in_their_order_and_every_arming_after_its_needs(self):
        # Without the UI replay the mock session arms the whole stack in one frame (up to the ARMED row).
        calls, logs, order, needs = self.arm(',native_gate_ui_replay=false,native_gate_ui_guard=false')
        self.assertFalse([l for l in logs if 'ERROR' in l and 'DEFAULT_SKIPPED' not in l], logs[-3:])
        self.assertTrue(any(' ARMED slot=p1 ' in l for l in logs))
        self.assertEqual([c[6:] for c in calls if c.startswith('STAGE ')], order)
        self.assertLess(calls.index('boot'), calls.index('STAGE arm_engine'))
        # The start seat's settle (armed when the probe loads, before the boot) and the rooms' attention (arm_pilot).
        self.assertLess(calls.index('pilot_seat_settle'), calls.index('boot'))
        self.assertLess(calls.index('STAGE arm_pilot'), calls.index('pilot_slots_room_attention'))
        self.assertLess(calls.index('boot'), calls.index('md_menu_state'))
        self.assertEqual(needs_broken(calls, needs), [])

    def test_ui_codes_is_armed_after_the_ui_replay(self):
        # The UI replay with its plain families (true): the session's full set needs X4's UI globals the mock has not.
        calls, logs, order, needs = self.arm(',native_gate_ui_replay=true')
        self.assertTrue(any(' ARMED slot=p1 ' in l for l in logs), [l for l in logs if 'ERROR' in l][-3:])
        self.assertEqual([c[6:] for c in calls if c.startswith('STAGE ')], order)
        self.assertIn('ui_codes', calls, [l for l in logs if 'ERROR' in l][-3:])
        self.assertLess(calls.index('ui_replay'), calls.index('ui_codes'))
        self.assertEqual(needs_broken(calls, needs), [])

    def test_the_order_check_finds_an_arming_before_its_need(self):
        self.assertEqual(needs_broken(['boot', 'ui_codes', 'ui_replay'], {'ui_codes': ['ui_replay']}), [('ui_codes', 'ui_replay')])
        self.assertEqual(needs_broken(['boot', 'ui_codes'], {'ui_codes': ['ui_replay']}), [('ui_codes', 'ui_replay')])
        self.assertEqual(needs_broken(['boot', 'ui_replay', 'ui_codes'], {'ui_codes': ['ui_replay']}), [])

    def test_every_stage_is_named_once_and_every_need_is_a_gate_method_the_probe_calls(self):
        defined = re.findall(r'^stages\.(\w+)=function\(', PROBE, re.M)
        arm = re.search(r"^local stages=\{ARM=\{([^}]*)\}", PROBE, re.M).group(1)
        order = re.findall(r"'(\w+)'", arm)
        self.assertEqual(len(order), len(set(order)))
        self.assertEqual(sorted(defined), sorted(order + list(STEPS)))
        self.assertEqual(defined, order + list(STEPS), 'the stages are defined in the order they run')
        block = re.search(r'^ NEEDS=\{(.*?)\}\}\}$', PROBE, re.M | re.S).group(1)
        for key, wanted in re.findall(r"(\w+)=\{([^}]*)\}", block):
            for name in [key] + re.findall(r"'(\w+)'", wanted):
                self.assertRegex(PROBE, r'gate\.%s\b' % name)


if __name__ == '__main__':
    unittest.main()
