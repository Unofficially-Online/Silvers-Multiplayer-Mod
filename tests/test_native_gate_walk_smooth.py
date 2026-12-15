"""native_gate_walk_smooth / native_gate_walk_smooth_rows (walk_smooth.h): probe arming after the own walk's
prediction, refusals, bad values, 'off', the status at the stride and the rows every tick, the option checker and the session
default. The module itself is tested in C (test_walk_smooth.h, synthetic); nothing here runs X4."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames
import test_native_gate_render_display as display
import test_native_gate_render_foot as foot
import test_native_gate_foot_predict as fpred

ROOT = Path(__file__).resolve().parents[1]
options = frames.options

WSM_MOCKS = fpred.FPRED_MOCKS + """
  gate.walk_smooth=function(mode) order[#order+1]='wsm:'..mode;return wsm_refused and 0 or 1 end
  gate.walk_smooth_rows=function() order[#order+1]='wsm_rows';return 1 end
  gate.walk_smooth_status=function() return 'mode=on armed=1 stage=armed pick=eye switches=0' end
  wsm_rows={}
  gate.walk_smooth_row=function(cursor)
    if cursor<#wsm_rows then return wsm_rows[cursor+1],cursor+1 end
    return nil
  end
"""
FPRED_ON = foot.STAGES+"X4LAN_CONFIG.native_gate_render_foot='follow';X4LAN_CONFIG.native_gate_foot_predict='present';"


class WalkSmoothProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp
    logs = display.RenderDisplayProbeTests.logs
    order = display.RenderDisplayProbeTests.order

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+WSM_MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def test_armed_after_the_own_walks_prediction_before_the_boot(self):
        self.start(FPRED_ON+"X4LAN_CONFIG.native_gate_walk_smooth='on';X4LAN_CONFIG.native_gate_walk_smooth_rows=true")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertEqual(self.order()[:8], ['rate:30', 'render:60', 'camera:extrapolate', 'motion:interpolate', 'foot:follow', 'fpred:present', 'wsm:on', 'wsm_rows'])
        self.assertIn('boot', self.order())
        self.assertTrue(any(line.endswith('WALK_SMOOTH_ARMED mode=on') for line in self.logs()))

    def test_true_is_on_and_observe_is_kept(self):
        self.start(FPRED_ON+'X4LAN_CONFIG.native_gate_walk_smooth=true')
        self.assertIn('wsm:on', self.order())
        self.setUp()
        self.start(FPRED_ON+"X4LAN_CONFIG.native_gate_walk_smooth='observe'")
        self.assertIn('wsm:observe', self.order())
        self.assertTrue(any(line.endswith('WALK_SMOOTH_ARMED mode=observe') for line in self.logs()))

    def test_a_refused_arm_never_starts_the_gate(self):
        self.start(FPRED_ON+'X4LAN_CONFIG.native_gate_walk_smooth=true;wsm_refused=true')
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED walk_smooth=on' in line for line in self.logs()))

    def test_bad_values_and_missing_prerequisites_fail_before_the_gate_hears_of_it(self):
        for broken in (FPRED_ON+"X4LAN_CONFIG.native_gate_walk_smooth='ahead'",
                       foot.STAGES+'X4LAN_CONFIG.native_gate_walk_smooth=true',
                       FPRED_ON+'X4LAN_CONFIG.native_gate_walk_smooth_rows=true',
                       FPRED_ON+"X4LAN_CONFIG.native_gate_walk_smooth='off';X4LAN_CONFIG.native_gate_walk_smooth_rows=true"):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith('wsm') for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_walk_smooth' in line for line in self.logs()), broken)

    def test_off_the_gate_never_hears_of_it(self):
        for off in ('', 'X4LAN_CONFIG.native_gate_walk_smooth=false;', "X4LAN_CONFIG.native_gate_walk_smooth='off';"):
            self.setUp()
            self.start(FPRED_ON+off+"gate.walk_smooth=function() error('not configured') end")
            self.assertEqual(self.lua.globals().loads, 1, off)
            self.assertFalse(any('WALK_SMOOTH' in line for line in self.logs()), off)


class WalkSmoothRowTests(unittest.TestCase):
    """WALK_SMOOTH follows the status stride with FOOT_PREDICT; WALK_SMOOTH_ROW lines drain the gate's ring every tick."""
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_status_and_rows(self):
        self.run_ticks(1, WSM_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_foot_predict='present';X4LAN_CONFIG.native_gate_foot_predict_rows=true;"
                         "X4LAN_CONFIG.native_gate_walk_smooth='on';X4LAN_CONFIG.native_gate_walk_smooth_rows=true;"
                         "fpred_rows={'seq=0 tick=2 lag=1'};wsm_rows={'seq=0 tick=2 d=2.0','seq=1 tick=2 d=2.5','seq=2 tick=3 d=3.0'}")
        self.lua.execute('for tick=2,4 do state.issued=tick;update() end')
        lines = self.lines()
        self.assertEqual(self.ticks(lines, 'WALK_SMOOTH'), [2, 3, 4])
        self.assertEqual(self.ticks(lines, 'FOOT_PREDICT'), [2, 3, 4])
        rows = [line.split('WALK_SMOOTH_ROW ')[1] for line in lines if 'WALK_SMOOTH_ROW ' in line]
        self.assertEqual(rows, ['seq=0 tick=2 d=2.0', 'seq=1 tick=2 d=2.5', 'seq=2 tick=3 d=3.0'])   # each row once
        self.assertEqual([line.split('FOOT_PREDICT_ROW ')[1] for line in lines if 'FOOT_PREDICT_ROW ' in line], ['seq=0 tick=2 lag=1'])
        self.assertTrue(any(' pick=eye switches=0' in line for line in lines if 'WALK_SMOOTH tick=' in line))

    def test_rows_only_with_their_key_and_nothing_when_off(self):
        self.run_ticks(1, WSM_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_foot_predict=true;X4LAN_CONFIG.native_gate_walk_smooth=true;wsm_rows={'seq=0 tick=2 d=2.0'}")
        self.lua.execute('for tick=2,3 do state.issued=tick;update() end')
        self.assertFalse(any('WALK_SMOOTH_ROW' in line for line in self.lines()))
        self.assertTrue(any('WALK_SMOOTH tick=' in line for line in self.lines()))
        self.setUp()
        self.run_ticks(1, WSM_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_foot_predict=true;X4LAN_CONFIG.native_gate_walk_smooth='off'")
        self.lua.execute('for tick=2,3 do state.issued=tick;update() end')
        self.assertFalse(any('WALK_SMOOTH' in line for line in self.lines()))


class WalkSmoothOptionTests(unittest.TestCase):
    BASE = display.RenderDisplayOptionTests.BASE

    def failures(self, text):
        return [f for f in options.check(text)[1] if 'walk_smooth' in f['rule']]

    def test_values_and_prerequisites(self):
        walk = self.BASE+'X4LAN_CONFIG.native_gate_render_camera = true\nX4LAN_CONFIG.native_gate_foot_predict = true\n'
        for value in ('true', "'on'", "'observe'", "'off'", 'false'):
            self.assertEqual(self.failures(walk+f'X4LAN_CONFIG.native_gate_walk_smooth = {value}\n'), [], value)
        for value in ("'present'", '1'):
            self.assertEqual(len(self.failures(walk+f'X4LAN_CONFIG.native_gate_walk_smooth = {value}\n')), 1, value)
        found = self.failures(self.BASE+'X4LAN_CONFIG.native_gate_render_camera = true\nX4LAN_CONFIG.native_gate_walk_smooth = true\n')
        self.assertEqual([f['bits'] for f in found], [['native_gate_foot_predict']])
        self.assertEqual(len(self.failures(walk+'X4LAN_CONFIG.native_gate_walk_smooth_rows = true\n')), 1)
        self.assertEqual(len(self.failures(walk+"X4LAN_CONFIG.native_gate_walk_smooth = 'off'\nX4LAN_CONFIG.native_gate_walk_smooth_rows = true\n")), 1)
        self.assertEqual(self.failures(walk+'X4LAN_CONFIG.native_gate_walk_smooth = true\nX4LAN_CONFIG.native_gate_walk_smooth_rows = true\n'), [])

    def test_the_rules_read_the_gate_and_probe_values(self):
        module = (ROOT/'src/native/engine/presentation/render/walk_smooth.h').read_text(encoding='utf-8')
        for word in ('"on"', '"observe"'):
            self.assertIn(word, module)
        lua = (ROOT/'src/native/engine/presentation/render/lua/walk_smooth_lua.h').read_text(encoding='utf-8')
        gate = ''.join((ROOT/'src/native/engine/core'/name).read_text(encoding='utf-8')
                       for name in ('gate.c', 'gate/methods.h'))   # the method list is generated there
        for name in ('walk_smooth', 'walk_smooth_rows', 'walk_smooth_status', 'walk_smooth_row'):
            self.assertIn('lua_'+name+'(lua_State', lua)
            self.assertIn('METHOD('+name+')', gate)
        arming = (ROOT/'src/native/engine/players/on_foot/foot_predict/arming.h').read_text(encoding='utf-8')
        self.assertIn('wsm_restore();', arming)
        rust = (ROOT/'src/native/rust/engine/players/on_foot/foot_predict/predict_arm.rs').read_text(encoding='utf-8')
        self.assertIn('walk_restore()', rust)
        self.assertIn("(mode=='on' or mode=='observe') and cfg.native_gate_foot_predict", probe.SOURCE)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_walk_smooth','on','native_gate_foot_predict'", defaults)
        self.assertIn("{'native_gate_walk_smooth_rows',", defaults)
        status = (ROOT/'src/native/engine/diagnostics/tests/test_status_row.h').read_text(encoding='utf-8')
        self.assertIn('X(walk_smooth_status)', status)


if __name__ == '__main__':
    unittest.main()
