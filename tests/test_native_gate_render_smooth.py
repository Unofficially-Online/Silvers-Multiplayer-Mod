"""native_gate_render_pacing, native_gate_render_background_fps and native_gate_render_smooth_watch (presentation/render/render_frames.h,
presentation/render/render_midstep.h, presentation/render/render_smooth.h): probe arming, refusals, the RENDER_SMOOTH rows, the option checker, the
session defaults' entries and tools/dev/render_smooth.py on rows as the gate writes them. The pacing and the measurement
themselves are tested in C (presentation/render/tests/test_render_smooth.h, on fake engine memory); nothing here runs X4."""
from pathlib import Path
import sys
import tempfile
import unittest
from native_text import code, module  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_gate_defaults as defaults   # noqa: E402
import render_smooth   # noqa: E402

options = frames.options

MOCKS = '''
  local gate=package.loadlib('gate')()
  gate.render_pacing=function(mode,background,display) order[#order+1]='pacing:'..mode..':'..background..':'..display;return pacing_refused and 0 or 1 end
  gate.render_smooth=function(on) order[#order+1]='smooth:'..on;return smooth_refused and 0 or 1 end
  gate.render_smooth_status=function(part) return part==0 and 'armed=1 valid=1 frames='..state.issued..'/0/0' or 'cat=c'..part..' n=0/0/0/0/0/0/0/0/0 hist=0' end
  gate.render_frames_status=gate.render_frames_status or function() return 'fps=60 ready=1 steps='..state.issued end
'''
FPS = 'X4LAN_CONFIG.native_gate_render_fps=60;'


class RenderPacingProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def logs(self):
        return [line for call in self.lua.globals().logs.values() for line in call.split('\n')]

    def order(self):
        return list(self.lua.globals().order.values())

    def test_absent_the_gate_keeps_its_own_pacing_and_is_not_asked(self):
        self.start(FPS+"\ngate.render_pacing=function() error('not configured') end\ngate.render_smooth=function() error('not configured') end")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertFalse(any('RENDER_PACING' in line or 'RENDER_SMOOTH' in line for line in self.logs()))

    def test_modes_and_the_background_cap_reach_the_gate_before_the_boot(self):
        for keys, call in (("X4LAN_CONFIG.native_gate_render_pacing='classic'", 'pacing:classic:0:0'),
                           ("X4LAN_CONFIG.native_gate_render_pacing='frames'", 'pacing:frames:0:0'),
                           ("X4LAN_CONFIG.native_gate_render_pacing='front'", 'pacing:front:0:0'),
                           ("X4LAN_CONFIG.native_gate_render_pacing='even';X4LAN_CONFIG.native_gate_render_background_fps=240", 'pacing:even:240:0'),
                           ('X4LAN_CONFIG.native_gate_render_background_fps=120', 'pacing:even:120:0'),
                           ('X4LAN_CONFIG.native_gate_render_display_test=144', 'pacing:even:0:144')):
            self.setUp()
            self.start(FPS+keys)
            self.assertEqual(self.lua.globals().loads, 1, keys)
            self.assertIn(call, self.order(), keys)
            self.assertLess(self.order().index(call), self.order().index('boot'), keys)
            self.assertTrue(any('RENDER_PACING_ARMED mode=' in line for line in self.logs()), keys)

    def test_a_refusal_or_an_older_gate_never_starts(self):
        for extra in ("X4LAN_CONFIG.native_gate_render_pacing='classic';pacing_refused=true",
                      "X4LAN_CONFIG.native_gate_render_pacing='classic'\ngate.render_pacing=nil",
                      'X4LAN_CONFIG.native_gate_render_smooth_watch=true;smooth_refused=true',
                      'X4LAN_CONFIG.native_gate_render_smooth_watch=true\ngate.render_smooth=nil'):
            self.setUp()
            self.start(FPS+extra)
            self.assertEqual(self.lua.globals().loads, 0, extra)
            self.assertNotIn('boot', self.order(), extra)
            self.assertTrue(any('REFUSED render_' in line for line in self.logs()), extra)

    def test_bad_values_fail_before_the_gate_hears_of_them(self):
        for broken in ("X4LAN_CONFIG.native_gate_render_pacing='classic'",                  # no render frames
                       FPS+"X4LAN_CONFIG.native_gate_render_pacing='fast'",
                       FPS+'X4LAN_CONFIG.native_gate_render_pacing=true',
                       FPS+'X4LAN_CONFIG.native_gate_render_background_fps=361',
                       FPS+'X4LAN_CONFIG.native_gate_render_background_fps=59.5',
                       FPS+'X4LAN_CONFIG.native_gate_render_display_test=30',
                       FPS+"X4LAN_CONFIG.native_gate_render_smooth_watch='on'"):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith(('pacing:', 'smooth:')) for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_render_' in line for line in self.logs()), broken)

    def test_the_watch_arms_the_measurement(self):
        self.start(FPS+'X4LAN_CONFIG.native_gate_render_smooth_watch=true')
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertIn('smooth:1', self.order())
        self.assertTrue(any(line.endswith('RENDER_SMOOTH_ARMED') for line in self.logs()))


class RenderFarProbeTests(unittest.TestCase):
    """native_gate_render_wide (stage 3 beyond the camera's zone): absent the gate is not asked (its own: 'far' since 9 Dec, off from
    5 Dec); true, false or 'far' reaches it before the boot, on top of stage 3; a refusal or an older gate never starts."""
    setUp = probe.SnapshotProbeTests.setUp
    start = RenderPacingProbeTests.start
    logs = RenderPacingProbeTests.logs
    order = RenderPacingProbeTests.order
    FAR = "\ngate.render_motion=function(mode) order[#order+1]='motion:'..mode;return 1 end\ngate.render_wide=function(on) order[#order+1]='far:'..on;return far_refused and 0 or 1 end\n"
    MOTION = FPS+"X4LAN_CONFIG.native_gate_render_motion='extrapolate';"

    def test_absent_the_gate_is_not_asked(self):
        self.start(self.MOTION+self.FAR+"gate.render_wide=function() error('not configured') end")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertFalse(any('RENDER_WIDE_ARMED' in line for line in self.logs()))

    def test_both_values_reach_the_gate_before_the_boot(self):
        for value, call in (('true', 'far:1'), ('false', 'far:0'), ("'far'", 'far:2')):
            self.setUp()
            self.start(self.MOTION+'X4LAN_CONFIG.native_gate_render_wide='+value+self.FAR)
            self.assertEqual(self.lua.globals().loads, 1, value)
            self.assertLess(self.order().index(call), self.order().index('boot'), value)
            self.assertTrue(any(line.endswith('RENDER_WIDE_ARMED on='+call[-1]) for line in self.logs()), value)

    def test_a_refusal_an_older_gate_or_a_bad_value_never_starts(self):
        for extra in (self.MOTION+'X4LAN_CONFIG.native_gate_render_wide=false;far_refused=true'+self.FAR,
                      self.MOTION+'X4LAN_CONFIG.native_gate_render_wide=false'+self.FAR+'gate.render_wide=nil'):
            self.setUp()
            self.start(extra)
            self.assertEqual(self.lua.globals().loads, 0, extra)
            self.assertTrue(any('REFUSED render_wide=0' in line for line in self.logs()), extra)
        for broken in (self.MOTION+"X4LAN_CONFIG.native_gate_render_wide='on'"+self.FAR, FPS+'X4LAN_CONFIG.native_gate_render_wide=true'+self.FAR):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith('far:') for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_render_wide' in line for line in self.logs()), broken)

    def test_the_option_rule_and_the_defaults_entry(self):
        base = RenderPacingOptionTests.BASE+"X4LAN_CONFIG.native_gate_render_motion = 'extrapolate'\n"

        def failures(text):
            return [f for f in options.check(text)[1] if 'render_wide' in f['rule']]
        for line in ('native_gate_render_wide = true', 'native_gate_render_wide = false', "native_gate_render_wide = 'far'"):
            self.assertEqual(failures(base+f'X4LAN_CONFIG.{line}\n'), [], line)
        self.assertEqual(len(failures(base+"X4LAN_CONFIG.native_gate_render_wide = 'near'\n")), 1)
        self.assertEqual(len(failures(RenderPacingOptionTests.BASE+'X4LAN_CONFIG.native_gate_render_wide = false\n')), 1)
        text = (ROOT / 'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_render_wide',", text)
        self.assertNotIn("{'native_gate_render_wide',true", text)   # a tuning key, never a session key (the gate's own: 'far' since 9 Dec)
        display = ROOT / 'src/native/engine/presentation/render/render_display'
        self.assertIn('static int rdisp_wide_on = 2;', (display / 'c_shared_wide.h').read_text(encoding='utf-8'))
        self.assertRegex((display / 'wide.h').read_text(encoding='utf-8'),
                         r'if \(rdisp_wide_on == 1\)\s*\{?\s*rdisp_sample_near\(')


class RenderSmoothRowTests(unittest.TestCase):
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_a_head_row_and_one_row_per_class_at_each_status_tick(self):
        self.run_ticks(1, MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute(FPS+'X4LAN_CONFIG.native_gate_render_smooth_watch=true')
        self.lua.execute('for tick=2,3 do state.issued=tick;update() end')
        lines = self.lines()
        self.assertEqual(self.ticks(lines, 'RENDER_SMOOTH'), [2, 3])
        self.assertEqual(self.ticks(lines, 'RENDER_SMOOTH_CAT'), [2]*6+[3]*6)
        self.assertEqual([line.split(' cat=')[1].split()[0] for line in lines if 'RENDER_SMOOTH_CAT tick=3 ' in line], ['c%d' % i for i in range(1, 7)])
        self.setUp()
        self.run_ticks(1, MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute(FPS+'for tick=2,3 do state.issued=tick;update() end')
        self.assertFalse(any('RENDER_SMOOTH' in line for line in self.lines()))


class RenderPacingOptionTests(unittest.TestCase):
    BASE = frames.RenderFpsOptionTests.BASE+'X4LAN_CONFIG.native_gate_render_fps = 60\n'

    def failures(self, text):
        return [f for f in options.check(text)[1] if any(k in f['rule'] for k in ('render_pacing', 'render_background_fps', 'render_smooth_watch', 'render_display_test'))]

    def test_values_and_prerequisites(self):
        for line in ("native_gate_render_pacing = 'even'", "native_gate_render_pacing = 'classic'", "native_gate_render_pacing = 'frames'",
                     "native_gate_render_pacing = 'front'",
                     'native_gate_render_background_fps = 240', 'native_gate_render_background_fps = 0', 'native_gate_render_smooth_watch = true',
                     'native_gate_render_display_test = 144',
                     'native_gate_render_smooth_watch = false'):
            self.assertEqual(self.failures(self.BASE+f'X4LAN_CONFIG.{line}\n'), [], line)
        for line in ("native_gate_render_pacing = 'fast'", 'native_gate_render_pacing = true', 'native_gate_render_background_fps = 361',
                     "native_gate_render_background_fps = 'low'", "native_gate_render_smooth_watch = 'on'", 'native_gate_render_display_test = 30'):
            self.assertEqual(len(self.failures(self.BASE+f'X4LAN_CONFIG.{line}\n')), 1, line)
        without = self.BASE.replace('X4LAN_CONFIG.native_gate_render_fps = 60\n', '')
        self.assertEqual([f['bits'] for f in self.failures(without+"X4LAN_CONFIG.native_gate_render_pacing = 'classic'\n")], [['native_gate_render_fps']])
        self.assertEqual([f['bits'] for f in self.failures(without+'X4LAN_CONFIG.native_gate_render_background_fps = 120\n')], [['native_gate_render_fps']])

    def test_the_rules_read_the_gate_and_probe_values(self):
        source = module(ROOT/'src/native/engine/presentation/render/render_frames.h')
        for needle in ('enum {RF_PACING_CLASSIC,RF_PACING_EVEN,RF_PACING_FRAMES,RF_PACING_FRONT};', '#define RF_BACKGROUND_FPS 60u', 'static int rf_pacing=RF_PACING_EVEN;'):
            self.assertIn(code(needle), code(source))
        self.assertIn("(pacing=='even' or pacing=='classic' or pacing=='frames' or pacing=='front')", probe.SOURCE)
        binding = module(ROOT/'src/native/engine/presentation/render/lua/render_display_lua.h')
        for mode in ('"even",4', '"classic",7', '"frames",6', '"front",5'):
            self.assertIn(code(mode), code(binding))

    def test_the_defaults_list_the_keys(self):
        self.assertIn('native_gate_render_pacing', defaults.TUNING_KEYS)
        self.assertIn('native_gate_render_background_fps', defaults.TUNING_KEYS)
        self.assertIn('native_gate_render_smooth_watch', defaults.DIAGNOSTIC_KEYS)
        self.assertIn('native_gate_render_display_test', defaults.DIAGNOSTIC_KEYS)
        on = {e[0]: e[1] for e in defaults.TABLE['on']}
        self.assertEqual(str(on['native_gate_render_fps']), '240')   # the ceiling: the gate caps it at the display's refresh rate


HEAD = '[X4LAN] NATIVE_GATE RENDER_SMOOTH tick=%d armed=1 valid=1 frames=%d/%d/%d measured=%d clock_stalls=%d adv_sum_x1000=0 objs_max=40 sample_us=20/21/30 frame_us=3/4/9'
CAT = '[X4LAN] NATIVE_GATE RENDER_SMOOTH_CAT tick=%d cat=%s n=%s hist=%s'
PRESENT = ('[X4LAN] NATIVE_GATE RENDER_PRESENT tick=%d steps=%d presents=%d/%d/%d per_step_x100=0 win_n=%d win_per_step_x100=%d win_p50_us=%d '
           'win_p90_us=0 win_p99_us=%d win_max_us=%d win_mean_us=%d step_mean_us=0')


def hist(**bins):
    h = [0]*34
    for k, v in bins.items():
        h[int(k[1:])] = v
    return ','.join(str(x) for x in h)


class RenderSmoothToolTests(unittest.TestCase):
    def log(self, lines):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        path = Path(folder.name)/'engine-output.log'
        path.write_text('\n'.join(lines)+'\n', encoding='utf-8')
        return str(path)

    def test_differences_of_the_cumulative_counters_over_the_range(self):
        # 600 steps between the rows at 30 steps a second, two frames a step: 60 fps
        lines = [PRESENT % (1200, 1200, 1200, 0, 1200, 1200, 200, 16000, 18000, 30000, 16667), HEAD % (1200, 1200, 0, 1200, 2399, 0),
                 CAT % (1200, 'zone', '2400/0/4800/0/0/0/500/1000/200', hist(b8=4800)),
                 CAT % (1200, 'far', '2400/1200/2400/1200/0/600000000/1000/20000/4000', hist(b0=1200, b16=1200)),
                 PRESENT % (1800, 1800, 1800, 0, 1800, 1200, 200, 16000, 19000, 40000, 16667), HEAD % (1800, 1800, 0, 1800, 3599, 2),
                 CAT % (1800, 'zone', '3600/0/7200/0/0/0/520/1100/210', hist(b8=7200)),
                 CAT % (1800, 'far', '3600/1800/3600/1800/0/900000000/1000/25000/5000', hist(b0=1800, b16=1800)),
                 '[X4LAN] NATIVE_GATE RENDER_FRAMES tick=1800 fps=240 eff_fps=240 x4_limit=0 pacing=even refresh=240 focused=1 hist=1/2/3/4/5 late=7',
                 '[X4LAN] NATIVE_GATE RENDER_MIDSTEP tick=1800 armed=1 frames=1800 behind_skips=0 slack_frames=3 mw_mean_us=2400']
        rep = render_smooth.report(self.log(lines), 1500)
        self.assertAlmostEqual(rep['present']['fps'], 60.0, delta=0.01)
        self.assertAlmostEqual(rep['present']['steps_s'], 30.0, delta=0.01)
        self.assertEqual((rep['present']['kinds'], rep['present']['max_ms']), ([600, 0, 600], 40.0))
        zone, far = rep['cats']['zone'], rep['cats']['far']
        self.assertEqual((zone['n'], zone['still'], zone['share_p50'], zone['judder']), (2400, 0.0, 8.5/16, 0.0))
        self.assertEqual((far['n'], far['still'], far['still_frames_share'], far['share_p90']), (1200, 0.5, 0.5, 16.5/16))
        self.assertAlmostEqual(far['judder'], 0.5)                       # err2 300 over 1200 object-frames: half a step
        self.assertEqual((far['jump_m'], far['jump_mrad'], far['share_max']), (25.0, 5.0, 1.0))   # the rows of the range only
        self.assertEqual(rep['slot10'], dict(step=600, render=0, mid=600, stalls=2, objs_max=40, sample_us='20/21/30', frame_us='3/4/9'))
        self.assertEqual((rep['frames']['pacing'], rep['midstep']['slack_frames']), ('even', '3'))
        text = render_smooth.text(rep)
        self.assertIn('60.0 fps, 30.00 steps/s, 2.00 frames per step', text)
        self.assertIn('step/render-only/midstep 600/0/600', text)
        self.assertRegex(text, r'far\s+1200\s+50\.0\s+50\.0\s+0\.00\s+1\.03\s+1\.00\s+0\.500')

    def test_no_base_row_counts_from_the_start_and_an_empty_range_says_so(self):
        lines = [PRESENT % (1800, 1800, 1800, 300, 0, 2100, 117, 30000, 50000, 60000, 28571), HEAD % (1800, 1800, 300, 0, 2099, 0),
                 CAT % (1800, 'shot', '100/100/400/400/0/100000000/1000/9000/0', hist(b0=400))]
        rep = render_smooth.report(self.log(lines), 1500)
        self.assertAlmostEqual(rep['present']['fps'], 35.0, delta=0.01)
        self.assertAlmostEqual(rep['present']['per_step'], 1.17, delta=0.001)
        self.assertEqual((rep['cats']['shot']['still'], rep['cats']['shot']['share_p50'], rep['present']['kinds']), (1.0, 0.0, [1800, 300, 0]))
        rep = render_smooth.report(self.log(lines), 5000)
        self.assertIsNone(rep['present'])
        self.assertIn('no RENDER_PRESENT windows', render_smooth.text(rep))


if __name__ == '__main__':
    unittest.main()
