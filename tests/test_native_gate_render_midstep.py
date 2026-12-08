"""native_gate_render_midstep (presentation/render/render_midstep.h): probe arming after the render-only frames, refusals, the
RENDER_MIDSTEP and RENDER_PRESENT rows, the option checker and the session defaults' entry. The midstep frame itself is
tested in C (presentation/render/tests/test_render_midstep.h); nothing here runs X4."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_gate_defaults as defaults   # noqa: E402
from native_text import module  # noqa: E402

options = frames.options

MIDSTEP_MOCKS = '''
  local gate=package.loadlib('gate')()
  gate.render_midstep=function(on) order[#order+1]='midstep:'..on;return midstep_refused and 0 or 1 end
  gate.render_midstep_status=function() return 'armed=1 installed=1 stage=running frames='..state.issued..' failures=0 restored=0' end
  gate.render_present_status=function() return 'steps='..state.issued..' presents=1/0/1 per_step_x100=200 win_n=2' end
  gate.render_frames_status=gate.render_frames_status or function() return 'fps=60 ready=1 steps='..state.issued end
'''


class RenderMidstepProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+MIDSTEP_MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def logs(self):
        return [line for call in self.lua.globals().logs.values() for line in call.split('\n')]

    def order(self):
        return list(self.lua.globals().order.values())

    def test_armed_after_the_render_frames_before_the_boot(self):
        self.start('X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=true')
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertEqual(self.order()[:4], ['rate:30', 'render:60', 'midstep:1', 'boot'])
        self.assertTrue(any(line.endswith('RENDER_MIDSTEP_ARMED') for line in self.logs()))

    def test_a_refused_midstep_never_starts_the_gate(self):
        self.start('X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=true;midstep_refused=true')
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED render_midstep=true: the gate answered 0' in line for line in self.logs()))

    def test_a_gate_without_render_midstep_is_named_as_older_than_its_probe(self):
        # 28 Nov: shipctl's fight take ran a reused overlay with rk18's gate (c7c7ece3, no render_midstep) under the
        # rk22 probe and defaults; the refusal said only 'render_midstep=true'
        self.start('X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=true\ngate.render_midstep=nil')
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED render_midstep=true: this gate has no render_midstep, older than its probe' in line
                            for line in self.logs()))

    def test_bad_values_and_missing_render_frames_fail_before_the_gate_hears_of_it(self):
        for broken in ('X4LAN_CONFIG.native_gate_render_midstep=true',
                       "X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep='on'",
                       'X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=1'):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith('midstep:') for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_render_midstep' in line for line in self.logs()), broken)

    def test_without_the_key_the_gate_never_hears_of_it(self):
        for off in ('X4LAN_CONFIG.native_gate_render_fps=60', 'X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=false'):
            self.setUp()
            self.start(off+"\ngate.render_midstep=function() error('not configured') end")
            self.assertEqual(self.lua.globals().loads, 1)
            self.assertFalse(any('RENDER_MIDSTEP' in line for line in self.logs()))


class RenderMidstepRowTests(unittest.TestCase):
    """RENDER_MIDSTEP rows with the key, RENDER_PRESENT rows with the render-only frames (the A/B's both sides)."""
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def arm_then(self, keys, last):
        self.run_ticks(1, MIDSTEP_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute(keys)
        self.lua.execute(f'for tick=2,{last} do state.issued=tick;update() end')
        return self.lines()

    def test_rows(self):
        lines = self.arm_then('X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_midstep=true', 4)
        self.assertEqual(self.ticks(lines, 'RENDER_MIDSTEP'), [2, 3, 4])
        self.assertEqual(self.ticks(lines, 'RENDER_PRESENT'), [2, 3, 4])
        self.assertTrue(any(' stage=running frames=3 ' in line for line in lines if 'RENDER_MIDSTEP tick=3' in line))
        self.setUp()
        lines = self.arm_then('X4LAN_CONFIG.native_gate_render_fps=60', 3)   # off: the presents still (the A/B's baseline)
        self.assertEqual(self.ticks(lines, 'RENDER_PRESENT'), [2, 3])
        self.assertFalse(any('RENDER_MIDSTEP' in line for line in lines))


class RenderMidstepOptionTests(unittest.TestCase):
    BASE = frames.RenderFpsOptionTests.BASE+'X4LAN_CONFIG.native_gate_render_fps = 60\n'

    def failures(self, text):
        return [f for f in options.check(text)[1] if 'render_midstep' in f['rule']]

    def test_values_and_prerequisites(self):
        for value in ('true', 'false'):
            self.assertEqual(self.failures(self.BASE+f'X4LAN_CONFIG.native_gate_render_midstep = {value}\n'), [], value)
        for value in ("'on'", '1'):
            self.assertEqual(len(self.failures(self.BASE+f'X4LAN_CONFIG.native_gate_render_midstep = {value}\n')), 1, value)
        without = self.BASE.replace('X4LAN_CONFIG.native_gate_render_fps = 60\n', '')
        self.assertEqual([f['bits'] for f in self.failures(without+'X4LAN_CONFIG.native_gate_render_midstep = true\n')], [['native_gate_render_fps']])

    def test_the_rule_reads_the_gate_and_probe_values(self):
        source = module(ROOT/'src/native/engine/presentation/render/render_midstep.h')
        self.assertIn('#define RMID_STOP_REASON 241u', source)
        self.assertIn('#define RMID_WAIT_SITE 0x12ae895u', source)
        self.assertIn("native_gate_render_midstep==true and cfg.native_gate_render_fps", probe.SOURCE)


class RenderMidstepDefaultsTests(unittest.TestCase):
    def test_a_session_default_after_the_render_frames_and_named(self):
        self.assertNotIn('native_gate_render_midstep', defaults.EXCLUDED_KEYS)
        self.assertIn('native_gate_render_midstep', defaults.ON_KEYS)
        self.assertLess(defaults.ON_KEYS.index('native_gate_render_fps'), defaults.ON_KEYS.index('native_gate_render_midstep'))
        text = (ROOT/'tools/dev/native_gate_defaults.lua').read_text()
        self.assertIn("[241]='render midstep'", text)


if __name__ == '__main__':
    unittest.main()
