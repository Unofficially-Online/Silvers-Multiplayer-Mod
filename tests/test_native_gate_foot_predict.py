"""native_gate_foot_predict / native_gate_foot_predict_rows (players/on_foot/foot_predict.h): probe arming after stage 2 and the
people on foot, refusals, bad values, the status at the stride and the rows every tick, the option checker and the session
default. The module itself is tested in C (players/on_foot/tests/test_foot_predict.h, synthetic); nothing here runs X4."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames
import test_native_gate_render_display as display
import test_native_gate_render_foot as foot
import native_text  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
options = frames.options

FPRED_MOCKS = foot.FOOT_MOCKS + """
  gate.foot_predict=function(mode) order[#order+1]='fpred:'..mode;return fpred_refused and 0 or 1 end
  gate.foot_predict_rows=function() order[#order+1]='fpred_rows';return 1 end
  gate.foot_predict_status=function() return 'mode=present armed=1 stage=armed slot=2 tick=0 lag=1 h=5 lead=5.00 ready=pa' end
  fpred_rows={}
  gate.foot_predict_row=function(cursor)
    if cursor<#fpred_rows then return fpred_rows[cursor+1],cursor+1 end
    return nil
  end
"""


class FootPredictProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp
    logs = display.RenderDisplayProbeTests.logs
    order = display.RenderDisplayProbeTests.order

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+FPRED_MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def test_armed_after_stage_2_and_the_people_on_foot_before_the_boot(self):
        self.start(foot.STAGES+"X4LAN_CONFIG.native_gate_render_foot='follow';X4LAN_CONFIG.native_gate_foot_predict='present';"
                   "X4LAN_CONFIG.native_gate_foot_predict_rows=true")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertEqual(self.order()[:7], ['rate:30', 'render:60', 'camera:extrapolate', 'motion:interpolate', 'foot:follow', 'fpred:present', 'fpred_rows'])
        self.assertIn('boot', self.order())
        self.assertTrue(any(line.endswith('FOOT_PREDICT_ARMED mode=present') for line in self.logs()))

    def test_true_is_present_and_observe_is_kept(self):
        self.start(foot.STAGES+'X4LAN_CONFIG.native_gate_foot_predict=true')
        self.assertIn('fpred:present', self.order())
        self.setUp()
        self.start(foot.STAGES+"X4LAN_CONFIG.native_gate_foot_predict='observe'")
        self.assertIn('fpred:observe', self.order())
        self.assertTrue(any(line.endswith('FOOT_PREDICT_ARMED mode=observe') for line in self.logs()))

    def test_a_refused_arm_never_starts_the_gate(self):
        self.start(foot.STAGES+'X4LAN_CONFIG.native_gate_foot_predict=true;fpred_refused=true')
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED foot_predict=present' in line for line in self.logs()))

    def test_bad_values_and_missing_prerequisites_fail_before_the_gate_hears_of_it(self):
        for broken in (foot.STAGES+"X4LAN_CONFIG.native_gate_foot_predict='ahead'",
                       "X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_motion='interpolate';X4LAN_CONFIG.native_gate_foot_predict=true",
                       foot.STAGES+'X4LAN_CONFIG.native_gate_foot_predict_rows=true'):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith('fpred') for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_foot_predict' in line for line in self.logs()), broken)

    def test_off_the_gate_never_hears_of_it(self):
        for off in ('', 'X4LAN_CONFIG.native_gate_foot_predict=false;'):
            self.setUp()
            self.start(foot.STAGES+off+"gate.foot_predict=function() error('not configured') end")
            self.assertEqual(self.lua.globals().loads, 1)
            self.assertFalse(any('FOOT_PREDICT' in line for line in self.logs()))


class FootPredictRowTests(unittest.TestCase):
    """FOOT_PREDICT follows the status stride; FOOT_PREDICT_ROW lines drain the gate's ring every tick."""
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_status_and_rows(self):
        self.run_ticks(1, FPRED_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_foot_predict='present';X4LAN_CONFIG.native_gate_foot_predict_rows=true;"
                         "fpred_rows={'seq=0 tick=2 lag=1','seq=1 tick=3 lag=1','seq=2 tick=4 lag=1'}")
        self.lua.execute('for tick=2,4 do state.issued=tick;update() end')
        lines = self.lines()
        self.assertEqual(self.ticks(lines, 'FOOT_PREDICT'), [2, 3, 4])
        rows = [line.split('FOOT_PREDICT_ROW ')[1] for line in lines if 'FOOT_PREDICT_ROW ' in line]
        self.assertEqual(rows, ['seq=0 tick=2 lag=1', 'seq=1 tick=3 lag=1', 'seq=2 tick=4 lag=1'])   # each row once
        self.assertTrue(any(' lead=5.00 ready=pa' in line for line in lines if 'FOOT_PREDICT tick=' in line))

    def test_rows_only_with_their_key(self):
        self.run_ticks(1, FPRED_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_foot_predict=true;fpred_rows={'seq=0 tick=2 lag=1'}")
        self.lua.execute('for tick=2,3 do state.issued=tick;update() end')
        self.assertFalse(any('FOOT_PREDICT_ROW' in line for line in self.lines()))


class FootPredictOptionTests(unittest.TestCase):
    BASE = display.RenderDisplayOptionTests.BASE

    def failures(self, text):
        return [f for f in options.check(text)[1] if 'foot_predict' in f['rule']]

    def test_values_and_prerequisites(self):
        camera = self.BASE+'X4LAN_CONFIG.native_gate_render_camera = true\n'
        for value in ('true', "'present'", "'observe'", 'false'):
            self.assertEqual(self.failures(camera+f'X4LAN_CONFIG.native_gate_foot_predict = {value}\n'), [], value)
        for value in ("'ahead'", '1'):
            self.assertEqual(len(self.failures(camera+f'X4LAN_CONFIG.native_gate_foot_predict = {value}\n')), 1, value)
        found = self.failures(self.BASE+"X4LAN_CONFIG.native_gate_render_motion = 'interpolate'\nX4LAN_CONFIG.native_gate_foot_predict = true\n")
        self.assertEqual([f['bits'] for f in found], [['native_gate_render_camera']])
        self.assertEqual(len(self.failures(camera+'X4LAN_CONFIG.native_gate_foot_predict_rows = true\n')), 1)
        self.assertEqual(self.failures(camera+'X4LAN_CONFIG.native_gate_foot_predict = true\nX4LAN_CONFIG.native_gate_foot_predict_rows = true\n'), [])

    def test_the_rules_read_the_gate_and_probe_values(self):
        module = native_text.module(ROOT/'src/native/engine/players/on_foot/foot_predict.h')
        for word in ('"present"', '"observe"'):
            self.assertIn(word, module)
        lua = (ROOT/'src/native/engine/players/on_foot/foot_predict/foot_predict_lua.h').read_text(encoding='utf-8')
        gate = (ROOT/'src/native/engine/core/gate.c').read_text(encoding='utf-8')
        for name in ('foot_predict', 'foot_predict_rows', 'foot_predict_status', 'foot_predict_row'):
            self.assertIn('lua_'+name+'(lua_State', lua)
            self.assertIn('METHOD('+name+')', gate)
        self.assertIn('fpred_restore();', gate)
        self.assertIn("(mode=='present' or mode=='observe') and cfg.native_gate_render_camera", probe.SOURCE)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_foot_predict','present','native_gate_render_camera native_gate_pilot_stock'", defaults)
        self.assertIn("{'native_gate_foot_predict_rows',", defaults)


if __name__ == '__main__':
    unittest.main()
