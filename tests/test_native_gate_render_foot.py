"""native_gate_render_foot / native_gate_render_foot_rows (presentation/render/render_foot.h): probe arming after the other render
stages, refusals, the status at the stride and the walk trace's rows every tick, the option checker, the session default,
the trace reader (tools/dev/walk_trace.py) on rows as the gate writes them (the jumps too), and the station test's 'stroll'
and 'jump' plans and its jump check. The
module itself is tested in C (presentation/render/tests/test_render_foot.h); nothing here runs X4."""
from pathlib import Path
import math
import re
import sys
import tempfile
import unittest
from native_text import code, module  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe
import test_native_gate_render_frames as frames
import test_native_gate_render_display as display

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import walk_trace  # noqa: E402
import station_walk_test  # noqa: E402
options = frames.options

FOOT_MOCKS = display.SMOOTH_MOCKS + """
  gate.render_foot=function(mode) order[#order+1]='foot:'..mode;return foot_refused and 0 or 1 end
  gate.render_foot_rows=function() order[#order+1]='foot_rows';return 1 end
  gate.foot_figure_pivot=function(mode) order[#order+1]='pivot:'..mode;return pivot_refused and 0 or 1 end
  gate.render_foot_figure=function(slot,id) order[#order+1]='figure:'..slot..':'..id;return 1 end
  gate.render_foot_status=function() return 'mode=move armed=1 active=1 stage=live why=- named=1 live=1 failures=0 restored=1' end
  foot_rows={}
  gate.render_foot_row=function(cursor)
    if cursor<#foot_rows then return foot_rows[cursor+1],cursor+1 end
    return nil
  end
"""
STAGES = ("X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_camera=true;"
          "X4LAN_CONFIG.native_gate_render_motion='interpolate';")


class RenderFootProbeTests(unittest.TestCase):
    setUp = probe.SnapshotProbeTests.setUp
    logs = display.RenderDisplayProbeTests.logs
    order = display.RenderDisplayProbeTests.order

    def start(self, extra):
        self.lua.execute(frames.PREREQUISITES+frames.MOCKS+FOOT_MOCKS+extra)
        self.lua.execute(probe.SOURCE);self.lua.execute('update();update();update()')

    def test_armed_after_the_render_stages_before_the_boot(self):
        self.start(STAGES+'X4LAN_CONFIG.native_gate_render_foot=true;X4LAN_CONFIG.native_gate_render_foot_rows=true')
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertEqual(self.order()[:6], ['rate:30', 'render:60', 'camera:extrapolate', 'motion:interpolate', 'foot:move', 'foot_rows'])
        self.assertIn('boot', self.order())
        self.assertTrue(any(line.endswith('RENDER_FOOT_ARMED mode=move') for line in self.logs()))

    def test_follow(self):
        self.start(STAGES+"X4LAN_CONFIG.native_gate_render_foot='follow'")
        self.assertEqual(self.order()[4], 'foot:follow')
        self.assertTrue(any(line.endswith('RENDER_FOOT_ARMED mode=follow') for line in self.logs()))

    def test_observe_needs_only_the_render_split(self):
        self.start("X4LAN_CONFIG.native_gate_render_foot='observe';X4LAN_CONFIG.native_gate_render_foot_rows=true")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertEqual(self.order()[:3], ['rate:30', 'foot:observe', 'foot_rows'])

    def test_a_refused_arm_never_starts_the_gate(self):
        self.start(STAGES+'X4LAN_CONFIG.native_gate_render_foot=true;foot_refused=true')
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED render_foot=move' in line for line in self.logs()))

    def test_bad_values_and_missing_prerequisites_fail_before_the_gate_hears_of_it(self):
        for broken in (STAGES+"X4LAN_CONFIG.native_gate_render_foot='sideways'",
                       "X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_motion='interpolate';X4LAN_CONFIG.native_gate_render_foot=true",
                       "X4LAN_CONFIG.native_gate_render_fps=60;X4LAN_CONFIG.native_gate_render_camera=true;X4LAN_CONFIG.native_gate_render_foot=true",
                       "X4LAN_CONFIG.native_gate_render_rng_split=false;X4LAN_CONFIG.native_gate_render_foot='observe'",
                       STAGES+'X4LAN_CONFIG.native_gate_render_foot_rows=true'):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith(('foot:', 'foot_rows')) for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_render_foot' in line for line in self.logs()), broken)

    def test_the_pivot_is_armed_after_the_follow(self):
        for value in ('true', "'on'"):
            for foot in ("'carry'", "'follow'", "'cycle'"):
                self.setUp()
                self.start(STAGES+f'X4LAN_CONFIG.native_gate_render_foot={foot};X4LAN_CONFIG.native_gate_foot_figure_pivot={value}')
                order = self.order()
                self.assertEqual(self.lua.globals().loads, 1, (value, foot))
                self.assertEqual(order[order.index('foot:'+foot.strip("'"))+1], 'pivot:on', (value, foot))
                self.assertLess(order.index('pivot:on'), order.index('boot'))
                self.assertTrue(any(line.endswith('FOOT_FIGURE_PIVOT_ARMED mode=on') for line in self.logs()))

    def test_the_pivot_off(self):
        for value in ('false', "'off'"):
            self.setUp()
            self.start(STAGES+f"X4LAN_CONFIG.native_gate_render_foot='carry';X4LAN_CONFIG.native_gate_foot_figure_pivot={value}")
            self.assertEqual(self.lua.globals().loads, 1, value)
            self.assertFalse(any(step.startswith('pivot:') for step in self.order()), value)
            self.assertFalse(any('FOOT_FIGURE_PIVOT' in line for line in self.logs()), value)

    def test_the_pivot_refused_or_wrong_never_starts_the_gate(self):
        self.start(STAGES+"X4LAN_CONFIG.native_gate_render_foot='carry';X4LAN_CONFIG.native_gate_foot_figure_pivot='on';pivot_refused=true")
        self.assertEqual(self.lua.globals().loads, 0)
        self.assertNotIn('boot', self.order())
        self.assertTrue(any('REFUSED foot_figure_pivot' in line for line in self.logs()))
        for broken in (STAGES+"X4LAN_CONFIG.native_gate_render_foot='carry';X4LAN_CONFIG.native_gate_foot_figure_pivot='sideways'",
                       STAGES+"X4LAN_CONFIG.native_gate_render_foot='move';X4LAN_CONFIG.native_gate_foot_figure_pivot='on'",
                       STAGES+"X4LAN_CONFIG.native_gate_foot_figure_pivot='on'"):
            self.setUp()
            self.start(broken)
            self.assertEqual(self.lua.globals().boots, 0, broken)
            self.assertFalse(any(step.startswith('pivot:') for step in self.order()), broken)
            self.assertTrue(any('ERROR' in line and 'native_gate_foot_figure_pivot' in line for line in self.logs()), broken)

    def test_without_the_key_the_gate_never_hears_of_it(self):
        self.start(STAGES+"gate.render_foot=function() error('not configured') end")
        self.assertEqual(self.lua.globals().loads, 1)
        self.assertFalse(any('RENDER_FOOT' in line for line in self.logs()))


class RenderFootRowTests(unittest.TestCase):
    """RENDER_FOOT follows the status stride; RENDER_FOOT_ROW lines drain the gate's ring every tick, held ticks included."""
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_status_and_rows(self):
        self.run_ticks(1, FOOT_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_render_foot=true;X4LAN_CONFIG.native_gate_render_foot_rows=true;"
                         "foot_rows={'seq=0 tick=2 kind=step','seq=1 tick=2 kind=render','seq=2 tick=3 kind=step'}")
        self.lua.execute('for tick=2,4 do state.issued=tick;update() end')
        lines = self.lines()
        self.assertEqual(self.ticks(lines, 'RENDER_FOOT'), [2, 3, 4])
        rows = [line.split('RENDER_FOOT_ROW ')[1] for line in lines if 'RENDER_FOOT_ROW ' in line]
        self.assertEqual(rows, ['seq=0 tick=2 kind=step', 'seq=1 tick=2 kind=render', 'seq=2 tick=3 kind=step'])   # each row once
        self.assertTrue(any(' named=1 live=1' in line for line in lines if 'RENDER_FOOT tick=' in line))

    def test_rows_only_with_their_key(self):
        self.run_ticks(1, FOOT_MOCKS.replace("local gate=package.loadlib('gate')()", "local gate=package.loadlib('gate')();order={}"))
        self.lua.execute("X4LAN_CONFIG.native_gate_render_foot=true;foot_rows={'seq=0 tick=2 kind=step'}")
        self.lua.execute('for tick=2,3 do state.issued=tick;update() end')
        self.assertFalse(any('RENDER_FOOT_ROW' in line for line in self.lines()))


class RenderFootOptionTests(unittest.TestCase):
    BASE = display.RenderDisplayOptionTests.BASE

    def failures(self, text):
        return [f for f in options.check(text)[1] if 'render_foot' in f['rule']]

    def test_values_and_prerequisites(self):
        stages = self.BASE+"X4LAN_CONFIG.native_gate_render_motion = 'interpolate'\nX4LAN_CONFIG.native_gate_render_camera = true\n"
        for value in ('true', "'move'", "'follow'", "'carry'", "'cycle'", "'observe'", 'false'):
            self.assertEqual(self.failures(stages+f'X4LAN_CONFIG.native_gate_render_foot = {value}\n'), [], value)
        for value in ("'sideways'", '1'):
            self.assertEqual(len(self.failures(stages+f'X4LAN_CONFIG.native_gate_render_foot = {value}\n')), 1, value)
        found = self.failures(self.BASE+"X4LAN_CONFIG.native_gate_render_motion = 'interpolate'\nX4LAN_CONFIG.native_gate_render_foot = true\n")
        self.assertEqual([f['bits'] for f in found], [['native_gate_render_camera']])
        self.assertEqual(self.failures(self.BASE+"X4LAN_CONFIG.native_gate_render_foot = 'observe'\n"), [])
        self.assertEqual(len(self.failures(stages+'X4LAN_CONFIG.native_gate_render_foot_rows = true\n')), 1)
        self.assertEqual(self.failures(stages+'X4LAN_CONFIG.native_gate_render_foot = true\nX4LAN_CONFIG.native_gate_render_foot_rows = true\n'), [])

    def pivot_failures(self, text):
        return [f for f in options.check(text)[1] if 'foot_figure_pivot' in f['rule']]

    def test_the_pivot_values_and_prerequisite(self):
        stages = self.BASE+"X4LAN_CONFIG.native_gate_render_motion = 'interpolate'\nX4LAN_CONFIG.native_gate_render_camera = true\n"
        for foot in ("'carry'", "'follow'", "'cycle'"):
            for value in ('true', "'on'", 'false', "'off'"):
                text = stages+f'X4LAN_CONFIG.native_gate_render_foot = {foot}\nX4LAN_CONFIG.native_gate_foot_figure_pivot = {value}\n'
                self.assertEqual(self.pivot_failures(text), [], (foot, value))
        self.assertEqual(len(self.pivot_failures(stages+"X4LAN_CONFIG.native_gate_render_foot = 'carry'\n"
                                                 "X4LAN_CONFIG.native_gate_foot_figure_pivot = 'sideways'\n")), 1)
        for foot in ('true', "'move'", "'observe'", None):
            text = stages+(f'X4LAN_CONFIG.native_gate_render_foot = {foot}\n' if foot else '')+"X4LAN_CONFIG.native_gate_foot_figure_pivot = 'on'\n"
            self.assertEqual([f['bits'] for f in self.pivot_failures(text)], [['native_gate_render_foot']], foot)
        self.assertEqual(self.pivot_failures(stages+"X4LAN_CONFIG.native_gate_foot_figure_pivot = false\n"), [])

    def test_the_pivot_is_wired_and_a_default_with_carry(self):
        engine = ROOT / 'src/native/engine'
        foot = (engine / 'presentation/render/render_foot/control.h').read_text()
        self.assertIn('static int rfoot_pivot_arm(int on, int started)', foot)
        self.assertIn('status_text(&row, "pivot", rfoot_pivot ? "on" : "off")', foot)
        for field in ('rfoot_pivot_frames', 'rfoot_pivot_held', 'rfoot_pivot_turn_max * 1000.0'):
            self.assertIn(field, foot[foot.index('status_text(&row, "pivot"'):])
        lua = module(engine / 'presentation/render/lua/render_display_lua.h')
        gate = module(engine / 'core/gate.c')
        self.assertIn('lua_foot_figure_pivot(lua_State', lua)
        self.assertIn('METHOD(foot_figure_pivot)', gate)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_foot_figure_pivot','on','native_gate_render_foot=carry',", defaults)
        self.assertLess(defaults.index("{'native_gate_render_foot','carry'"), defaults.index("{'native_gate_foot_figure_pivot','on'"))
        self.assertIn("foot_figure_pivot={'render_foot'}", probe.SOURCE)

    def test_the_rules_read_the_gate_and_probe_values(self):
        foot = module(ROOT/'src/native/engine/presentation/render/render_foot.h')
        self.assertIn('#define RFOOT_STOP_REASON 234u', foot)
        for word in ('"move"', '"follow"', '"carry"', '"cycle"', '"observe"'):
            self.assertIn(word, foot)
        lua = module(ROOT/'src/native/engine/presentation/render/lua/render_display_lua.h')
        gate = module(ROOT/'src/native/engine/core/gate.c')
        for name in ('render_foot', 'render_foot_rows', 'render_foot_figure', 'render_foot_status', 'render_foot_row'):
            self.assertIn('lua_'+name+'(lua_State', lua)
            self.assertIn('METHOD('+name+')', gate)
        self.assertIn(code('rfoot_check()) {finish(RFOOT_STOP_REASON)'), code(gate))
        self.assertIn("((mode=='move' or mode=='follow' or mode=='carry' or mode=='cycle') and cfg.native_gate_render_motion and cfg.native_gate_render_camera)", probe.SOURCE)
        self.assertIn("gate.render_foot_figure(k,figure)", probe.SOURCE)
        registry = (ROOT/'docs/LOCKSTEP-REGISTRY.txt').read_text(encoding='utf-8')
        self.assertIn('234 RFOOT_STOP_REASON', registry)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_render_foot','carry','native_gate_render_motion native_gate_render_camera'", defaults)
        self.assertIn("[234]='render foot'", defaults)


def row(seq, tick, render, us, cam, figure=None, walk=1):
    text = 'seq=%d tick=%d kind=%s us=%d s=%.4f sc=%.4f walk=%d cam=%.0f,%.0f,%.0f,0,0,1000' % (
        seq, tick, 'render' if render else 'step', us, -0.5 if render else -1.0, 0.5 if render else 0.0, walk, cam[0] * 1000, cam[1] * 1000, cam[2] * 1000)
    if figure:
        place, elapsed, drawn = figure
        text += ' p2=000abc:%d:%.0f,%.0f,%.0f:100:%.0f,%.0f,%.0f:-:-:00a1/%.0f,00b2/%.0f*0' % (
            drawn, place[0] * 1000, place[1] * 1000, place[2] * 1000, place[0] * 1000, place[1] * 1000, place[2] * 1000, elapsed * 10000, 5000)
    return '[=ERROR=] 1.0 [X4LAN] NATIVE_GATE RENDER_FOOT_ROW ' + text


class WalkTraceTests(unittest.TestCase):
    """walk_trace.py on rows as the gate writes them: a walk at 1.2 m/s, a render-only frame in every other gap."""

    def write(self, lines):
        handle = tempfile.NamedTemporaryFile('w', suffix='.log', delete=False, encoding='utf-8')
        handle.write('\n'.join(lines) + '\n');handle.close()
        self.addCleanup(lambda: Path(handle.name).unlink())
        return handle.name

    def trace(self, held, figure_held=False, freeze=False, back_every=0):
        lines, seq, us = [], 0, 0
        for tick in range(100, 160):
            x = 0.04 * (tick - 100)
            elapsed = 0.0 if freeze else ((tick - 100) * (1 / 30.0)) % 1.0
            fx = x - (0.06 if back_every and tick % back_every == 0 else 0.0)
            lines.append(row(seq, tick, False, us, (x, 1.5, 0), ((fx, 0, 2), elapsed, 0)));seq += 1
            if tick % 2:
                us += 16000
                cam = (x, 1.5, 0) if held else (x + 0.02, 1.5, 0)
                fig = (fx, 0, 2) if figure_held else (fx + 0.02, 0, 2)
                lines.append(row(seq, tick, True, us, cam, (fig, elapsed, 0 if figure_held else 1)));seq += 1
                us += 17000
            else:
                us += 33000
        return self.write(lines)

    def test_held_frames_and_judder(self):
        held = walk_trace.report(self.trace(held=True, figure_held=True))
        smooth = walk_trace.report(self.trace(held=False))
        self.assertEqual(held['frames']['steps'], 60)
        self.assertAlmostEqual(held['frames']['frames_per_step'], 1.5, places=2)
        self.assertEqual(held['camera']['held_render'], 30)
        self.assertEqual(smooth['camera']['held'], 0)
        self.assertGreater(held['camera']['judder_rms'], 0.5)
        self.assertLess(smooth['camera']['judder_rms'], 0.1)
        self.assertEqual(held['figures'][2]['motion']['held_render'], 30)
        self.assertEqual(smooth['figures'][2]['motion']['held'], 0)
        self.assertEqual(smooth['figures'][2]['drawn_frames'], 30)
        self.assertAlmostEqual(smooth['figures'][2]['step_speed_mps']['median'], 1.2, places=3)

    def test_steps_back_and_their_period(self):
        r = walk_trace.report(self.trace(held=False, back_every=8))
        self.assertGreaterEqual(r['figures'][2]['steps_back'], 5)
        self.assertEqual(r['figures'][2]['slow_period_steps'], 8)

    def test_animation_advance(self):
        a = walk_trace.report(self.trace(held=False))['figures'][2]['animation']
        self.assertGreater(a['step'], 50)
        self.assertEqual(a['frozen'], 0)
        self.assertLessEqual(a['restarted'], 2)
        self.assertAlmostEqual(a['increment_ms']['median'], 1000 / 30.0, places=0)
        f = walk_trace.report(self.trace(held=False, freeze=True))['figures'][2]['animation']
        self.assertEqual(f['step'], 0)
        self.assertEqual(f['frozen'], 59)

    def test_the_scripts_walks(self):
        lines = Path(self.trace(held=False)).read_text(encoding='utf-8').splitlines()
        avatar = '[Scripts] 1.0 *** Context:md.X4LAN_UiReplay.AvatarStep<inst:1>: [X4LAN] FOOT_AVATAR_AT slot=2 room=0x1 at=position.[0m, 0m, 0m] yaw=0 body_room=0x1 steps=%d time=1 body_at=position.[0m, 0m, 0m] body_yaw=0 apart=1.5 placed=%d walked=%d'
        lines += [avatar % (30, 1, 3), avatar % (60, 1, 7), avatar % (90, 2, 11)]
        r = walk_trace.report(self.write(lines))
        self.assertEqual(r['figures'][2]['asks'], {'walks': 8, 'placements': 1, 'steps': 60, 'per_s': 4.0})

    def test_parse_line(self):
        r = walk_trace.parse_line(row(7, 11, True, 123, (1, 2, 3), ((0.5, 0, -1), 0.25, 1)))
        self.assertEqual((r['seq'], r['tick'], r['render'], r['us']), (7, 11, True, 123))
        self.assertEqual(r['cam'], (1.0, 2.0, 3.0))
        p = r['people'][2]
        self.assertTrue(p['drawn'])
        self.assertEqual(p['local'], (0.5, 0.0, -1.0))
        self.assertIsNone(p['player'])
        self.assertEqual(p['current'], ('00a1', 0.25))
        self.assertTrue(math.isclose(p['yaw'], 0.1))

    def test_midstep_frames_and_cut_rows(self):
        line = row(7, 11, True, 123, (1, 2, 3), ((0.5, 0, -1), 0.25, 1)).replace('kind=render', 'kind=mid')
        r = walk_trace.parse_line(line)
        self.assertTrue(r['render'] and r['mid'])
        self.assertFalse(walk_trace.parse_line(row(7, 11, True, 123, (1, 2, 3), None))['mid'])
        self.assertIsNone(walk_trace.parse_line(line[:line.index(' s=')]))     # X4's log cut the row
        lines = Path(self.trace(held=False)).read_text(encoding='utf-8').splitlines()
        lines = [l.replace('kind=render', 'kind=mid') for l in lines]
        f = walk_trace.report(self.write(lines))['frames']
        self.assertEqual(f['mid_frames'], f['render_frames'])
        self.assertGreater(f['mid_frames'], 0)


def jump_row(seq, tick, render, cam_y, slot, figure_y, player_y, lift, ground):
    """A row of one other player's figure (slot) with its player's place and the j<slot> field, the camera at height cam_y."""
    text = 'seq=%d tick=%d kind=%s us=%d s=%.4f sc=0 walk=1 cam=0,%.0f,0,0,0,1000' % (seq, tick, 'render' if render else 'step', seq * 16000,
                                                                                      0.5 if render else 0.0, cam_y * 1000)
    text += ' p%d=000abc:2:0,%.0f,1000:100:0,%.0f,1000:0,%.0f,1500:100:00a1/0*0' % (slot, (figure_y + lift) * 1000, (figure_y + lift) * 1000, player_y * 1000)
    if ground is not None:
        text += ' j%d=%.0f:%d' % (slot, lift * 1000, ground)
    return '[=ERROR=] 1.0 [X4LAN] NATIVE_GATE RENDER_FOOT_ROW ' + text


def jump_lines(slot, first_air, jumps=2, every=40, cam=None):
    """A player standing at eye height 1.6 m who jumps `jumps` times (X4's 0.5 m: 3.13 m/s up, 9.81 m/s2) from tick
    first_air - 1 on, every `every` ticks; its figure on the floor at 0.1 m, lifted as the gate draws it; a render-only
    frame after every step. cam: this client's own camera rises with that player (its own client's rows)."""
    lines, seq = [], 0
    for tick in range(first_air - 10, first_air + every * jumps + 10):
        phase = (tick - first_air + 1) % every if tick >= first_air - 1 else every
        t = phase / 30.0
        rise = 3.13 * t - 0.5 * 9.81 * t * t if 0 < phase and 3.13 * t - 0.5 * 9.81 * t * t > 0 and tick < first_air - 1 + every * jumps else 0.0
        ground = 0 if rise > 0 else 1
        if cam is not None:
            lines.append(jump_row(seq, tick, False, 1.6 + rise, 3 - slot, 0.1, 1.6, 0.0, 1))
        else:
            lines.append(jump_row(seq, tick, False, 1.6, slot, 0.1, 1.6 + rise, rise, ground))
        seq += 1
        if cam is None:
            lines.append(jump_row(seq, tick, True, 1.6, slot, 0.1, 1.6 + rise, rise * 1.02 if rise else 0.0, ground))
            seq += 1
    return lines


class JumpTraceTests(unittest.TestCase):
    write = WalkTraceTests.write

    def test_parse_the_jump_field(self):
        r = walk_trace.parse_line(jump_row(3, 40, False, 1.6, 2, 0.1, 2.0, 0.4, 0))
        self.assertEqual((r['people'][2]['lift'], r['people'][2]['ground']), (0.4, 0))
        self.assertTrue(r['people'][2]['followed'])
        self.assertNotIn('lift', walk_trace.parse_line(jump_row(3, 40, False, 1.6, 2, 0.1, 2.0, 0.4, None))['people'][2])

    def test_jumps_counted_with_their_rise_and_lift(self):
        j = walk_trace.report(self.write(jump_lines(2, 100)))['figures'][2]['jump']
        self.assertEqual(j['jumps'], 2)
        for each in j['each']:
            self.assertGreaterEqual(each['air_steps'], 18)
            self.assertAlmostEqual(each['rise_m'], 0.499, delta=0.01)
            self.assertAlmostEqual(each['lift_m'], 0.499 * 1.02, delta=0.01)
            self.assertGreater(each['lifted_frames'], 30)
        self.assertEqual(j['each'][0]['tick'], 100)
        self.assertEqual(walk_trace.report(self.write(jump_lines(2, 100, jumps=0)))['figures'][2]['jump']['jumps'], 0)

    def test_the_station_jump_check(self):
        viewer, own = self.write(jump_lines(2, 100)), self.write(jump_lines(2, 100, cam=True))
        seen = []
        station_walk_test.jump_check(lambda name, ok, detail: seen.append((name, ok, detail)), [viewer, own], 2, 2)
        self.assertEqual(seen[0][:2], ('jumped', True), seen)
        self.assertIn('own camera rose 0.50 m', seen[0][2])
        # the figure not lifted on the other client (the gate drew it on its floor): fails
        flat = [re.sub(r'j2=\d+:', 'j2=0:', l) for l in jump_lines(2, 100)]
        seen = []
        station_walk_test.jump_check(lambda name, ok, detail: seen.append((name, ok, detail)), [self.write(flat), own], 2, 2)
        self.assertFalse(seen[0][1])
        # fewer jumps than pressed: fails
        seen = []
        station_walk_test.jump_check(lambda name, ok, detail: seen.append((name, ok, detail)), [viewer, own], 2, 3)
        self.assertFalse(seen[0][1])


class OwnPickCheckTests(unittest.TestCase):
    """The station test's 'own pick' check: a crosshair read that names the reader's own figure fails it."""
    def failures(self, texts):
        s = station_walk_test.SCENARIOS['jump']
        clients = {k: {'after': {at: [('crosshair_look', True, text)] for at, text in zip(s['own_pick'][k], texts)}} for k in (1, 2)}
        seen = []
        station_walk_test.own_pick_check(lambda name, ok, detail: seen.append((name, ok, detail)), clients, s)
        self.assertEqual([x[0] for x in seen], ['own pick', 'own pick'])
        return sum(1 for x in seen if not x[1])

    def test_own_figure_in_the_crosshair_fails(self):
        self.assertEqual(self.failures(['crosshair none', 'crosshair name=Talk comp=7 conn=connectionui whose=figure1', 'crosshair none', 'crosshair none']), 0)
        self.assertEqual(self.failures(['crosshair none', 'crosshair name=Talk comp=1452043 conn=connectionui whose=own2', 'crosshair none', 'crosshair none']), 2)
        self.assertEqual(self.failures(['crosshair none']), 2)                            # reads missing


class FigureRefusedTests(unittest.TestCase):
    """A refused figure install (players/on_foot/foot_figure.h: FOOT_FIGURE_REFUSED with the reason and the site) is a stop for the
    station test, as a gate stop is: never silent."""
    write = WalkTraceTests.write

    def test_a_refused_figure_install_is_a_stop(self):
        log = self.write(['[=ERROR=] 9.0 [X4LAN] NATIVE_GATE FOOT_FIGURE_OWN slot=2 id=1452043 hidden=0',
                          '[=ERROR=] 9.0 [X4LAN] NATIVE_GATE FOOT_FIGURE_REFUSED slot=2 figure=0/0/0/0/0/0/0 why=pick_cas@7190a2'])
        stops = station_walk_test.parse(log)['stops']
        self.assertEqual(len(stops), 1)
        self.assertIn('why=pick_cas@7190a2', stops[0])
        armed = self.write(['[=ERROR=] 9.0 [X4LAN] NATIVE_GATE FOOT_FIGURE_STATUS slot=2 figure=2/16280b/0/0/0/0/1 why=-@0'])
        self.assertEqual(station_walk_test.parse(armed)['stops'], [])

    def test_the_probe_logs_the_install_either_way(self):
        source = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn("log('FOOT_FIGURE_REFUSED slot='..k..' '..tostring(status))", source)
        self.assertIn("log('FOOT_FIGURE_STATUS slot='..k..' '..tostring(status))", source)
        self.assertIn("'FOOT_FIGURE_REFUSED' in line", (ROOT/'tools/dev/action_tests.py').read_text(encoding='utf-8'))


class StrollPlanTests(unittest.TestCase):
    def test_the_jump_plan(self):
        s = station_walk_test.SCENARIOS['jump']
        text = station_walk_test.plan('jump')
        self.assertIn("'input','state',36,1", text)
        self.assertIn('native_gate_render_foot_rows=true', s['sets'])
        for k in (1, 2):
            first, count = s['jumps'][k]
            presses = [x[0] for x in s[k] if x[1:4] == ('input', 'state', station_walk_test.JUMP) and x[4] == 1]
            releases = [x[0] for x in s[k] if x[1:4] == ('input', 'state', station_walk_test.JUMP) and x[4] == 0]
            self.assertEqual(len(presses), count)
            self.assertEqual(presses[0], first)
            self.assertTrue(all(r - p == 3 for p, r in zip(presses, releases)))
            self.assertTrue(all(b - a >= 40 for a, b in zip(presses, presses[1:])))     # X4's jump: about 19 ticks in the air
            self.assertEqual(max(x[0] for x in s[k]), s['last'][k])
            self.assertGreater(presses[0], max(x[0] for x in s[k] if x[1] == 'foot_meet'))
            # then the own figure held, a half turn, the crosshair read with the figure ahead, the turn back, the hold off
            reads = s['own_pick'][k]
            self.assertTrue(all((at, 'crosshair_look') in s[k] for at in reads))
            holds = [x for x in s[k] if x[1] == 'avatar_hold']
            self.assertEqual([h[2] for h in holds], [True, False])
            turn = [x[0] for x in s[k] if x[1:4] == ('input', 'state', station_walk_test.TURN_RIGHT)]
            self.assertEqual(turn[1] - turn[0], 14)                                         # 14 x 0.2333 rad: about half a turn
            self.assertTrue(holds[0][0] < turn[0] and turn[1] < min(reads) and max(reads) < holds[1][0])
            down = [x[0] for x in s[k] if x[1:4] == ('input', 'state', station_walk_test.LOOK_DOWN)]
            up = [x for x in s[k] if x[1:4] == ('input', 'state', station_walk_test.LOOK_UP)]
            self.assertEqual(len(down), 6)
            self.assertEqual(sum(b - a for a, b in zip(down[0::2], down[1::2])), up[1][0] - up[0][0])   # looked up as far as down
            self.assertTrue(all(a < r < b for a, r, b in zip(down[1::2], reads[1:], down[2::2] + [up[0][0]])))
            self.assertGreater(min(reads), max(presses) + 20)
        self.assertIn("'crosshair_look'", text)
        self.assertIn("'avatar_hold',true", text)

    def test_the_stroll_plan(self):
        text = station_walk_test.plan('stroll')
        self.assertIn("'foot_meet',1,6,720", text)
        self.assertIn("'foot_meet',2,34,700", text)
        s = station_walk_test.SCENARIOS['stroll']
        for k in (1, 2):
            self.assertEqual(max(x[0] for x in s[k]), s['last'][k])
            self.assertIn(s['up'][k][1], [x[0] for x in s[k] if x[1] == 'foot_where'])


def ET_text(element):
    """An element's markup, to look for a row's name in it."""
    import xml.etree.ElementTree as ET
    return ET.tostring(element, encoding='unicode')


class FigureRetireTests(unittest.TestCase):
    """The stand-in figures of earlier sessions come back with the save; each session start signals every slot again.
    A newer signal for a figure's slot (or any, for a figure whose slot is no player's) retires it, on every client."""

    def setUp(self):
        import xml.etree.ElementTree as ET
        doc = ET.parse(ROOT/'tools/dev/native_gate_ui_replay.xml')
        self.avatar = next(c for c in doc.iter('cue') if c.get('name') == 'Avatar')
        subs = self.avatar.find('cues')
        self.retire = next(c for c in subs.findall('cue') if c.get('name') == 'AvatarRetire')

    def test_it_hears_the_figures_signal_after_its_own(self):
        signal = self.retire.find('conditions/event_object_signalled')
        self.assertEqual((signal.get('object'), signal.get('param')), ('player.galaxy', "'x4lan_avatar'"))
        check = self.retire.find('conditions/check_value').get('value')
        self.assertIn('event.param2 == parent.$slot', check)            # its own slot's newer figure
        self.assertIn('not (parent.$slot ge 1)', check)                # a figure for no player (slot 0 from older saves)
        self.assertIn('player.age gt @parent.$born', check)            # never the signal that made it
        born = [s for s in self.avatar.find('actions').findall('set_value') if s.get('name') == '$born']
        self.assertEqual([s.get('exact') for s in born], ['player.age'])
        self.assertIsNone(self.retire.get('instantiate'))                # one per figure

    def test_it_takes_the_figure_out_and_ends(self):
        actions = self.retire.find('actions')
        self.assertEqual(actions.find('do_if/do_if/remove_actor_from_room').get('actor'), 'parent.$body')
        self.assertEqual(actions.find('do_if/destroy_object').get('object'), 'parent.$body')
        self.assertEqual(actions.find('cancel_cue').get('cue'), 'parent')

    def test_slots_one_two_three_and_eight(self):
        # the condition as MD evaluates it, for the slots of the session and a figure of an older save (slot 0)
        def retires(own, signalled, born=1.0, now=2.0):
            return ((signalled == own) or not (own >= 1)) and now > born
        for k in (1, 2, 3, 8):
            self.assertTrue(retires(k, k))                    # the next session's figure for the same slot
            self.assertFalse(retires(k, k, born=2.0))         # its own signal
            for other in (1, 2, 3, 8):
                if other != k:
                    self.assertFalse(retires(k, other))       # another slot's figure leaves it alone
            self.assertTrue(retires(0, k))                    # a figure for nobody goes at any player's signal


class FigureLiftTests(unittest.TestCase):
    """A player that a lift carries is seen riding it (native_gate_foot_avatar_lift, a session default): X4's NPC walk keeps
    the figure on the floor of the room's paths, which has no moving platform, so the figure is PLACED at its player's
    place at every step while its player rides, and while it then stands; also when it stands where the walk could not
    take it. A function of simulated state only (its player's place at the step), the same on every client."""

    def setUp(self):
        import xml.etree.ElementTree as ET
        doc = ET.parse(ROOT/'tools/dev/native_gate_ui_replay.xml')
        self.avatar = next(c for c in doc.iter('cue') if c.get('name') == 'Avatar')
        subs = self.avatar.find('cues')
        self.lift = next(c for c in subs.findall('cue') if c.get('name') == 'AvatarLift')
        self.step = next(c for c in subs.findall('cue') if c.get('name') == 'AvatarStep')

    def test_the_switch_reaches_every_slots_figure(self):
        signal = self.lift.find('conditions/event_object_signalled')
        self.assertEqual((signal.get('object'), signal.get('param')), ('player.galaxy', "'x4lan_avatar_lift'"))
        self.assertIn('parent.$slot * 10 + 1', self.lift.find('conditions/check_value').get('value'))
        start = {s.get('name'): s.get('exact') for s in self.avatar.find('actions').findall('set_value')}
        for name, value in (('$liftok', 'false'), ('$carried', 'false'), ('$rise', '0'), ('$py', '0.0')):
            self.assertEqual(start[name], value, name)   # off until the probe says otherwise
        core = (ROOT/'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertIn('local ride=a.lift and (a.landing and 2 or 1) or 0', core)
        self.assertIn("'x4lan_avatar_lift',k*10+ride", core)
        probe = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('lift=cfg.native_gate_foot_avatar_lift==true', probe)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_foot_avatar_lift',true,'native_gate_foot_avatars',", defaults)

    def test_landing_rechecks_the_figure_after_a_ride_without_replaying_the_animation(self):
        start = {s.get('name'): s.get('exact') for s in self.avatar.findall('actions/set_value')}
        self.assertEqual((start['$landingok'], start['$landuntil']), ('false', '0'))
        probe = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('landing=cfg.native_gate_foot_avatar_landing==true', probe)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("'native_gate_foot_avatar_landing'", defaults.split('D.EXCLUDED={')[1].split('D.TUNING={')[0])
        signal = 'event.param2 == parent.$slot * 10 + 2'
        self.assertIn(signal, self.lift.find('conditions/check_value').get('value'))
        modes = {s.get('name'): s.get('exact') for s in self.lift.findall('actions/set_value')}
        self.assertEqual(modes['parent.$landingok'], signal)
        self.assertIn('or parent.$landingok', modes['parent.$liftok'])
        ride = next(e for e in self.step.iter('do_elseif') if 'parent.$liftok' in e.get('value'))
        arm = next(e for e in ride.findall('do_if') if 'parent.$landingok' in e.get('value'))
        self.assertIn('parent.$rise ge 24', arm.get('value'))
        self.assertIn('parent.$carried and parent.$steps lt parent.$landuntil', arm.get('value'))
        self.assertEqual(arm.find('set_value').get('exact'), 'parent.$steps + 60')
        retry = next(e for e in self.step.iter('do_if') if 'parent.$body.room != player.room' in e.get('value'))
        self.assertIn('parent.$landingok and parent.$steps lt parent.$landuntil', retry.get('value'))
        place = retry.find('add_actor_to_room')
        self.assertEqual((place.get('actor'), place.get('object'), place.get('triggeranimation')),
                         ('parent.$body', 'player.room', '$newroom'))
        hide = next(e for e in self.step.iter('do_elseif') if e.find('remove_actor_from_room') is not None)
        self.assertEqual(hide.find("set_value[@name='parent.$landuntil']").get('exact'), '0')

    def test_a_figure_that_x4_moved_out_of_its_players_room_is_placed_again(self):
        # The Hyperion runs of 14 Dec: X4 put the figure into the carrier's bridge (at its place on the deck) after a lift
        # ride while its player stood in the deck; only a change of the player's own room placed it again.
        start = {s.get('name'): s.get('exact') for s in self.avatar.findall('actions/set_value')}
        for name, value in (('$roomok', 'false'), ('$lostat', '0'), ('$fixrun', '0'), ('$fixnext', '0'), ('$act', "'none'")):
            self.assertEqual(start[name], value, name)   # off until the probe says otherwise
        room = next(c for c in self.avatar.find('cues').findall('cue') if c.get('name') == 'AvatarRoom')
        signal = room.find('conditions/event_object_signalled')
        self.assertEqual((signal.get('object'), signal.get('param')), ('player.galaxy', "'x4lan_avatar_room'"))
        self.assertEqual(room.find('actions/set_value').get('exact'), 'event.param2 == parent.$slot * 10 + 1')
        core = (ROOT/'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertIn("'x4lan_avatar_room',k*10+(a.room and 1 or 0)", core)
        self.assertLess(core.index("'x4lan_avatar_lift',"), core.index("'x4lan_avatar_room',"))   # once a session, with the lift
        probe = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('room=cfg.native_gate_foot_avatar_room==true', probe)
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_foot_avatar_room',true,'native_gate_foot_avatars',", defaults)
        walks = next(e for e in self.step.iter('do_elseif') if e.get('value') == 'parent.$walks and player.room')
        values = {s.get('name'): s.get('exact') for s in walks.findall('set_value')}
        # lost: the player kept its room (no new room) and the figure is in another one
        self.assertEqual(values['$lost'], 'parent.$shown and (not $newroom) and @parent.$body.room and '
                                          'parent.$body.room != player.room')
        order = [e.get('name') for e in walks.findall('set_value')]
        self.assertLess(order.index('$newroom'), order.index('$lost'))
        self.assertLess(order.index('$lost'), order.index('$placed0'))
        rows = ET_text(walks)
        self.assertIn('FOOT_AVATAR_ROOMLOST', rows)   # recorded with the switch off too
        self.assertIn('FOOT_AVATAR_ROOMBACK', rows)
        fix = next(e for e in walks.findall('do_if') if 'parent.$roomok' in e.get('value'))
        self.assertEqual(fix.get('value'), '$lost and parent.$roomok and parent.$placed == $placed0 and '
                                           'parent.$fixrun lt 12 and parent.$steps ge parent.$fixnext')
        children = list(walks)
        chain_end = max(i for i, e in enumerate(children) if e.tag == 'do_else')
        self.assertGreater(children.index(fix), chain_end)   # after every other placement of the step
        place = fix.find('add_actor_to_room')
        self.assertEqual((place.get('actor'), place.get('object'), place.get('triggeranimation')),
                         ('parent.$body', 'player.room', 'false'))   # standing, no entry animation again
        position = place.find('position')
        self.assertEqual(position.get('y'), '$at.y - parent.$drop')
        sets = {s.get('name'): s.get('exact') for s in fix.findall('set_value')}
        self.assertEqual(sets['parent.$fixnext'], 'parent.$steps + parent.$fixrun')   # 1, 2, .. 12 steps apart
        self.assertEqual(sets['parent.$room'], 'player.room')
        self.assertIn('FOOT_AVATAR_ROOMFIX', ET_text(fix))
        hide = next(e for e in self.step.iter('do_elseif') if e.find('remove_actor_from_room') is not None)
        for name in ('parent.$lostat', 'parent.$fixrun', 'parent.$fixnext'):
            self.assertEqual(hide.find("set_value[@name='%s']" % name).get('exact'), '0', name)
        # every placement and walk names itself for the rows
        acts = {s.get('exact') for s in self.step.iter('set_value') if s.get('name') == 'parent.$act'}
        self.assertEqual(acts, {"if $newroom then 'enter' else 'place'", "'lift'",
                                "if parent.$roomok then 'walkok' else 'walk'", "'nowalk'", "'fix'"})

    def test_the_walk_ask_is_checked_first_and_placed_where_x4_says_no(self):
        # The Hyperion pair of 15 Dec: every loss came one step after a walk ask (our own start_actor_walk), the figure
        # ~2 m from its player but in the next room. With the switch on, X4's walk check comes first; no walk -> placed.
        start = {s.get('name'): s.get('exact') for s in self.avatar.findall('actions/set_value')}
        for name, value in (('$walkok', '0'), ('$walkno', '0'), ('$walknull', '0'), ('$nowalk', 'false'), ('$holds', '0')):
            self.assertEqual(start[name], value, name)
        ask = next(e for e in self.step.iter('do_if') if e.get('value') == '$ask')
        gate = next(e for e in ask.findall('do_if') if e.get('value') == 'parent.$roomok')
        check = next(gate.iter('check_walk_path'))
        self.assertEqual((check.get('actor'), check.get('end'), check.get('result'), check.get('checkstate')),
                         ('parent.$body', 'player.room', '$can', 'false'))
        walk_at = next(ask.iter('start_actor_walk')).find('position')
        end = check.find('end')
        for axis in 'xyz':
            self.assertEqual(end.get(axis), walk_at.get(axis), axis)   # the very place the walk asks for
        children = list(ask)
        walk = next(e for e in children if e.tag == 'do_if' and e.get('value') == '$can')
        self.assertLess(children.index(gate), children.index(walk))
        self.assertIsNotNone(walk.find('start_actor_walk'))
        nowalk = children[children.index(walk) + 1]
        self.assertEqual(nowalk.tag, 'do_else')
        self.assertIsNone(nowalk.find('start_actor_walk'))
        place = nowalk.find('add_actor_to_room')
        self.assertEqual((place.get('object'), place.get('triggeranimation')), ('player.room', 'false'))
        self.assertIn('FOOT_AVATAR_NOWALK', ET_text(nowalk))
        # switch off: $can stays true and the walk is as before (no check)
        sets = [s for s in children if s.tag == 'set_value']
        self.assertEqual((sets[0].get('name'), sets[0].get('exact')), ('$can', 'true'))
        # a walk the check let through that moved the figure all the same: no walk within 3 m of that spot
        walks = next(e for e in self.step.iter('do_elseif') if e.get('value') == 'parent.$walks and player.room')
        lost = next(e for e in walks.findall('do_if') if e.get('value') == '$lost and parent.$lostat == 0')
        hold = lost.find('do_if')
        self.assertEqual(hold.get('value'), "parent.$roomok and (parent.$act == 'walkok')")
        self.assertEqual(hold.find("set_value[@name='parent.$nowalk']").get('exact'), 'true')
        self.assertIn('ge 9.0', ET_text(gate))
        hide = next(e for e in self.step.iter('do_elseif') if e.find('remove_actor_from_room') is not None)
        self.assertEqual(hide.find("set_value[@name='parent.$nowalk']").get('exact'), 'false')
        self.assertIn('FOOT_AVATAR_WALKCHECK', ET_text(self.step))

    def test_the_placement_reads_the_simulation_only(self):
        branch = next(e for e in self.step.iter('do_elseif') if '$liftok' in e.get('value'))
        place = branch.find('add_actor_to_room')
        self.assertEqual((place.get('actor'), place.get('object'), place.get('triggeranimation')), ('parent.$body', 'player.room', 'false'))
        self.assertIn('$at.y - parent.$drop', place.find('position').get('y'))
        text = ET_text = (ROOT/'tools/dev/native_gate_ui_replay.xml').read_text(encoding='utf-8')
        for name in ('$dy', '$dh', '$off'):
            self.assertIn('<set_value name="%s" exact=' % name, ET_text)
        # every input is the player's simulated place at the step and the figure's own (no view, no frame count)
        self.assertNotIn('render', branch.get('value'))
        self.assertIn('<set_value name="parent.$py" exact="($at.y)f"/>', text)

    def test_slots_one_three_and_eight_ride_and_walk_again(self):
        # the decision as MD makes it per step: (dy, dh) the player's vertical and floor motion, off: the figure from its aim
        def run(steps, liftok=True):
            rise, carried, settled, since, out = 0, False, True, 40, []
            for dy, dh, off in steps:
                rise = min(rise + 1, 30) if (dy > 0.005 and dy > dh) else max(rise - 2, 0)
                place = liftok and ((rise >= 24) or (carried and (dh * 30 < 0.25 or dy > 0.005)) or (settled and since >= 30 and dh * 30 < 0.1 and off > 0.7))
                carried = place
                since = 0 if place else since + 1
                out.append(place)
            return out
        envoy = [(0.0, 0.0, 1.3)] * 5 + [(0.030, 0.0235, 0.0)] * 298 + [(0.0, 0.0, 0.0)] * 60 + [(0.0, 0.063, 0.3)] * 30
        eclipse = [(0.0, 0.0, 0.0)] * 5 + [(0.0074, 0.0, 0.0)] * 300 + [(0.0, 0.0, 0.0)] * 30
        jump = [(0.0, 0.063, 0.2)] * 10 + [(0.05, 0.063, 0.2)] * 8 + [(0.05, 0.063, 0.2)] * 8 + [(0.0, 0.063, 0.2)] * 20
        stair = [(0.03, 0.063, 0.3)] * 120
        for slot in (1, 3, 8):   # the decision has no slot in it: the same for every slot's figure
            got = run(envoy)
            self.assertTrue(got[0])                      # standing on the platform where the walk cannot go: placed
            self.assertTrue(all(got[5:5 + 298]))         # through the whole inclined ride
            self.assertTrue(all(got[303:363]))           # and while it stands at the other deck
            self.assertFalse(any(got[364:]))             # it walks off: the walk again
            self.assertFalse(any(run(eclipse)[:5]))       # at rest beside its player: walked as before
            self.assertTrue(all(run(eclipse)[5 + 24:305]))   # a vertical lift: from the 24th step of the ride
            self.assertFalse(any(run(jump)), slot)        # a jump while walking is no ride
            self.assertFalse(any(run(stair)), slot)       # nor a stair
            self.assertFalse(any(run(envoy, liftok=False)))   # switched off: as before


if __name__ == '__main__':
    unittest.main()
