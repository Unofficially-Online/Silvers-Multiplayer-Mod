"""The feature matrix's aim (tools/dev/fm_rig_aim.lua) and its rig patch / report rules (tools/dev/feature_matrix.py).
Synthetic: a simulated view in LuaJIT (lupa), no X4. Whether X4's look axes move the view as modelled here is measured
only in live runs (the 'fm_aim ... rate=' rows)."""
from pathlib import Path
import math
import random
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools/dev')]
from lupa.luajit21 import LuaRuntime                                          # noqa: E402
import feature_matrix as fm                                                    # noqa: E402

AIM = ROOT / 'tools/dev/fm_rig_aim.lua'

SIM = r'''
local FMA = X4LAN_FM_AIM
-- A view that follows the look axes with a lag: each tick the wanted angle moves by the axis value times the rate, the
-- view goes half the way there (so it runs on after the pulses stop, past a narrow box).
return function(ty, tp, hw, hp, segs_o, o, lag)
  local W = {yaw = 0, pitch = 0, want_yaw = 0, want_pitch = 0, input = {}, axis_calls = 0}
  local function wrap(x) return (x + math.pi) % (2 * math.pi) - math.pi end
  local io = {
    read = function()
      local hit = math.abs(wrap(W.yaw - ty)) <= hw and math.abs(W.pitch - tp) <= hp
      return hit, hit and 'target' or nil
    end,
    axis = function(axis, value) W.input[axis] = value; W.axis_calls = W.axis_calls + 1 end,
    facing = function() return W.yaw end}
  local S = FMA.search(io, FMA.raster(segs_o), o)
  local rows, n = {}, 0
  while not S.done and n < 20000 do
    n = n + 1
    W.want_yaw = W.want_yaw + (W.input[FMA.YAW] or 0) * FMA.RATE_YAW
    W.want_pitch = W.want_pitch + (W.input[FMA.PITCH] or 0) * FMA.RATE_PITCH
    W.yaw = W.yaw + (W.want_yaw - W.yaw) * (lag or 0.5)
    W.pitch = W.pitch + (W.want_pitch - W.pitch) * (lag or 0.5)
    local row = S.step()
    if row then rows[#rows + 1] = row end
  end
  local held = 0
  for _, v in pairs(W.input) do if v ~= 0 then held = held + 1 end end
  local final_hit = io.read()
  return S.result, S.why or '', S.ticks, table.concat(rows, '\n'), held, final_hit, wrap(W.yaw - ty)
end
'''


class Search(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(AIM.read_text(encoding='utf-8'))
        self.run_sim = self.lua.execute(SIM)

    def table(self, d):
        t = self.lua.table()
        for k, v in d.items():
            t[k] = self.lua.table(*v) if isinstance(v, (list, tuple)) else v
        return t

    def sim(self, ty, tp, hw, hp, raster, limit=4000, lag=0.5):
        return self.run_sim(ty, tp, hw, hp, self.table(raster), self.table({'limit': limit}), lag)

    def test_a_narrow_seat_anywhere_on_the_turn_is_aimed_and_held(self):
        rnd = random.Random(7)
        for _ in range(40):
            ty = rnd.uniform(-math.pi, math.pi)
            tp = rnd.choice([0.0, 0.12])
            result, why, ticks, rows, held, final_hit, err = self.sim(ty, tp, 0.006, 0.03, {'full': True, 'rows': [0, 0.12]})
            self.assertEqual(result, 'aimed', (ty, tp, why, rows[-300:]))
            self.assertTrue(final_hit, (ty, err))
            self.assertLess(abs(err), 0.0061)
            self.assertEqual(held, 0, 'an axis was left pressed')
            self.assertLess(ticks, 2 * 2 * 420 + 200)

    def test_a_person_beside_the_facing_is_found_within_the_rows(self):
        for ty in (-0.4, -0.168, 0.0, 0.156, 0.4):
            for tp in (0.0, 0.1, 0.25):
                result, why, ticks, rows, held, final_hit, err = self.sim(ty, tp, 0.05, 0.08, {'width': 0.45, 'rows': [0, 0.1, 0.2, 0.3], 'side': 1 if ty >= 0 else -1})
                self.assertEqual(result, 'aimed', (ty, tp, why))
                self.assertTrue(final_hit)
                self.assertLess(ticks, 1800)

    def test_no_target_ends_as_aim_failed_with_the_axes_released(self):
        result, why, ticks, rows, held, final_hit, err = self.sim(1.0, 2.0, 0.01, 0.01, {'width': 0.45, 'rows': [0, 0.1]})
        self.assertEqual((result, why), ('aim_failed', 'raster_end'))
        self.assertEqual(held, 0)
        self.assertIn('fm_aim aim_failed why=raster_end', rows)
        self.assertIn('rate=0.015', rows)                  # the measured net yaw per net pulse at 1.0 (the facing read; the view lags)

    def test_the_tick_cap_ends_it(self):
        result, why, ticks, rows, held, final_hit, err = self.sim(1.0, 2.0, 0.01, 0.01, {'full': True, 'rows': [0, 0.1]}, limit=300)
        self.assertEqual((result, why, ticks), ('aim_failed', 'limit', 301))
        self.assertEqual(held, 0)

    def test_a_slow_view_runs_past_and_the_closing_brings_it_back(self):
        result, why, ticks, rows, held, final_hit, err = self.sim(0.8, 0.0, 0.004, 0.03, {'full': True, 'rows': [0]}, lag=0.2)
        self.assertEqual(result, 'aimed', (why, rows[-400:]))
        self.assertIn('fm_aim seen', rows)
        self.assertTrue(final_hit)

    def test_raster_rows(self):
        segs = self.lua.eval('X4LAN_FM_AIM.raster')(self.table({'width': 0.45, 'rows': [0, 0.1], 'side': -1}))
        got = [(segs[i].axis, segs[i].sign, segs[i].pulses) for i in range(1, len(segs) + 1)]
        self.assertEqual(got, [(0xd, -1, 28), (0xd, 1, 56), (0xe, 1, 7), (0xd, -1, 56)])


WORLD = r"""
-- A ship's stand-up place: the seat's box at yaw SY (narrow), the walking turn key (state 29) turns 0.2333 rad a tick,
-- the look axes as in SIM (no lag here), the crosshair names the seat only inside the box.
local SY, HW, seated = ...
W = {yaw = 0, pitch = 0, keys = {}, axes = {}, clicks = 0, tick = 0}
local function wrap(x) return (x + math.pi) % (2 * math.pi) - math.pi end
function W.advance()
  if W.keys[29] == 1 then W.yaw = W.yaw + 0.2333 end
  W.yaw = W.yaw + (W.axes[0xd] or 0) * 0.016
  W.pitch = W.pitch + (W.axes[0xe] or 0) * 0.014
end
function W.on_seat() return math.abs(wrap(W.yaw - SY)) <= HW and math.abs(W.pitch) <= 0.05 end
local gate = {
  pilot_stock_inject = function(kind, id, v) if kind == 'state' then W.keys[id] = v else W.axes[id] = v end return 1 end,
  pilot_stock_local = function(kind, id, v) if id == 0x82 and v == 1 then W.clicks = W.clicks + 1 end return 1 end}
local C = {
  GetCurrentCrosshairMessage = function() return {messageID = W.on_seat() and 5 or 0} end,
  GetMessageDetails3 = function(id) return {componentID = 900, connectionName = 'con_seat'} end,
  GetCompSlotControlPosition = function() return 'pilot' end,
  GetContextByClass = function() return 900 end}
local env = {GetActionInfo = function() return 'Take command', true end}
local tools = {gate = gate, foot_facing = function() return W.yaw, {x = 0, y = 0, z = 0} end,
  foot_where = function() return 'player=1 occupied=' .. (seated and '900' or '0') .. ' room=1' end}
return {C = C, env = env, tools = tools, state = {}, plain = function(v) return tostring(v) end}
"""


class SeatLook(unittest.TestCase):
    def look(self, sy, hw=0.006, seated=False, aim_only=False, ticks=2400):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute('X4LAN_MISSION_BOT = {}')
        lua.execute((ROOT / 'tools/dev/native_gate_bot_suit_seat.lua').read_text(encoding='utf-8'))
        lua.execute(AIM.read_text(encoding='utf-8'))
        ctx = lua.execute(WORLD, sy, hw, seated)
        lua.globals().X4LAN_MISSION_BOT.FM_AIM_ONLY = aim_only or None
        look = lua.globals().X4LAN_MISSION_BOT.suit_seat_look(ctx, '900', lua.table())
        w, rows, n = lua.globals().W, [], 0
        while not look.done and n < ticks:
            n += 1
            w.advance()
            row = look.step(n)
            if row:
                rows.append(row)
        return look, w, rows, n

    def test_the_seat_between_two_key_steps_is_found_by_the_fine_search_and_clicked(self):
        look, w, rows, n = self.look(0.2333 * 5 + 0.11)      # half-way between two key steps: the key turn misses it
        self.assertEqual(look.result, 'clicked', rows[-3:])
        self.assertTrue(any('fine_search start' in r for r in rows))
        self.assertEqual(w.clicks, 1)
        self.assertTrue(w.on_seat())
        self.assertEqual([k for k, v in w['keys'].items() if v] + [k for k, v in w['axes'].items() if v], [])

    def test_aim_only_stops_on_the_seat_without_a_click(self):
        look, w, rows, n = self.look(-2.0, aim_only=True)
        self.assertEqual(look.result, 'aimed', rows[-3:])
        self.assertEqual(w.clicks, 0)
        self.assertTrue(w.on_seat())

    def test_seated_already_ends_at_once(self):
        look, w, rows, n = self.look(1.0, seated=True)
        self.assertEqual((look.result, n), ('seated', 1))

    def test_no_seat_in_reach_is_aim_failed(self):
        look, w, rows, n = self.look(1.0, hw=0.0)
        self.assertEqual(look.result, 'aim_failed', rows[-2:])
        self.assertTrue(rows[-1].startswith('fm_aim aim_failed why=raster_end'))


TALK = r"""
local PY, FIG = ...
local K = X4LAN_UI_REPLAY_CORE
W = {yaw = 0, pitch = 0, axes = {}, clicked = false}
local function wrap(x) return (x + math.pi) % (2 * math.pi) - math.pi end
function W.advance()
  W.yaw = W.yaw + (W.axes[0xd] or 0) * 0.016
  W.pitch = W.pitch + (W.axes[0xe] or 0) * 0.014
end
K.UI_FINES = 40
function K.crosshair_read(tools)
  if FIG and math.abs(wrap(W.yaw - FIG)) <= 0.03 and W.pitch >= 0.05 and W.pitch <= 0.35 then
    return {comp = '55', text = 'id=4 name=Talk possible=true comp=55 type=firstperson'}
  end
  if math.abs(wrap(W.yaw - PY)) <= 0.05 and W.pitch >= 0.05 and W.pitch <= 0.35 then
    return {comp = '77', text = 'id=3 name=Talk possible=true comp=77 type=firstperson'}
  end
  return nil
end
-- the stock talk after its walk: the turn phase (one row), then the sweep this file replaces, then the click
function K.person_talk(tools, metres, mode)
  local T = {phase = 'turn', fines = 0, person = {id = '77'}, ticks = 0}
  function T.release() end
  function T.step(i)
    if T.phase == 'turn' then T.seen_fines = T.fines; T.phase = 'sweep'; return 'talk_faces A distance=1.63 error=-0.168 turns=8 fines=40 up=-0.04' end
    if T.phase == 'click' then T.done = true; W.clicked = true; return 'talk_result clicked=local' end
    return 'stock sweep'
  end
  return T
end
local tools = {gate = {pilot_stock_inject = function(kind, id, v) W.axes[id] = v return 1 end},
  foot_facing = function() return W.yaw, {x = 0, y = 0, z = 0} end,
  env = {ConvertStringToLuaID = function(s) return s end,
    GetComponentData = function(c, what) return c == '55' and 'x4lan_figure_character_player_macro' or 'character_macro' end}}
return tools
"""


class PersonTalk(unittest.TestCase):
    def talk(self, py, mode=None, fig=None):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute('X4LAN_UI_REPLAY_CORE = {}')
        tools = lua.execute(TALK, py, fig)
        lua.execute(AIM.read_text(encoding='utf-8'))
        T = lua.globals().X4LAN_UI_REPLAY_CORE.person_talk(tools, 15, mode)
        w, rows, n = lua.globals().W, [], 0
        while not T.done and n < 4000:
            n += 1
            w.advance()
            row = T.step(n)
            if row:
                rows.append(row)
        return T, w, rows

    def test_a_person_0_17_rad_off_is_aimed_and_clicked_by_the_stock_click(self):
        T, w, rows = self.talk(-0.17)
        self.assertEqual(T.seen_fines, 34)                    # the stock fines capped at 6
        self.assertTrue(any(r.startswith('talk_aimed fm_search') for r in rows), rows[-3:])
        self.assertTrue(w.clicked)
        self.assertNotIn('stock sweep', rows)

    def test_aim_mode_and_a_person_out_of_reach(self):
        T, w, rows = self.talk(0.2, mode='aim')
        self.assertTrue(rows[-1].startswith('talk_aimed fm_search'))
        self.assertFalse(w.clicked)
        T, w, rows = self.talk(1.5)
        self.assertTrue(rows[-1].startswith('talk_failed aim_failed'), rows[-1])


    def test_another_players_figure_in_front_is_passed_over(self):
        # rc3 B1i 13 Dec: P2's search stopped on P1's stand-in figure (UI_TALK result=figure)
        T, w, rows = self.talk(-0.17, mode='aim', fig=-0.08)
        self.assertTrue(rows[-1].startswith('talk_aimed fm_search'), rows[-1])
        self.assertIn('comp=77', rows[-1])
        T, w, rows = self.talk(1.5, mode='aim', fig=-0.08)
        self.assertTrue(rows[-1].startswith('talk_failed aim_failed'), rows[-1])


class RigPatch(unittest.TestCase):
    def test_the_aim_file_goes_into_the_tree_as_a_bot_file(self):
        with tempfile.TemporaryDirectory() as d:
            tree = Path(d)
            dev = tree / 'tools/dev'
            dev.mkdir(parents=True)
            (dev / 'native_gate_bot_suit_seat.lua').write_text("x\n   look.seat = seat\n   click(1)\n", encoding='utf-8')
            (dev / 'native_gate_ui_replay_core.lua').write_text("  elseif op=='seat_look' then\n", encoding='utf-8')
            (dev / 'action_tests.py').write_text("('talk', 'until', '^talk_(result|failed)', 'person_talk', a.metres, 3000)\ndef sync_check(check, logs, run_dir):\n" + fm.SYNC_OLD, encoding='utf-8')
            # the crewed-ship patch of the same call (crew_patch) needs its own MD file: not this test's part
            with mock.patch.object(fm, 'crew_patch', lambda tree: None):
                fm.rig_patch(tree)
                fm.rig_patch(tree)
            self.assertEqual((dev / 'native_gate_bot_zz_fm_aim.lua').read_bytes(), AIM.read_bytes())
            text = (dev / 'action_tests.py').read_text(encoding='utf-8')
            self.assertIn("'person_talk', a.metres, %d)" % fm.TALK_TICKS, text)
            self.assertEqual(text.count(fm.SYNC_MARK), 1)
            self.assertEqual(text.count('def relay_released('), 1)

    def test_this_tree_has_the_relay_end_rule_already(self):
        text = (Path(__file__).resolve().parents[1] / 'tools/dev/action_tests.py').read_text(encoding='utf-8')
        self.assertEqual(fm.sync_patch(text), text)
        self.assertEqual(text.count(fm.SYNC_MARK), 1)


class Report(unittest.TestCase):
    B1 = next(c for c in fm.CELLS if c[0] == 'B1')

    def test_an_aim_failed_talk_is_rig_and_a_failed_conversation_is_not(self):
        rig = [('aimed', 'FAIL', 'player 1: the crosshair named the person: talk_failed aim_failed (the crosshair never named 1532407) fm_aim aim_failed why=raster_end', 1),
               ('aimed', 'ok', 'player 2: the crosshair named the person: talk_aimed fm_search id=1', 2)]
        out = fm.cell_result(self.B1, 'DONE', rig, 't')
        self.assertEqual(out[1]['result'], 'RIG')
        self.assertTrue(out[1]['why'].startswith('RIG: the rig did not aim'))
        real = [('aimed', 'ok', 'player 1: talk_aimed fm_search id=1', 1), ('talked', 'FAIL', 'player 1: no conversation', 1)]
        self.assertEqual(fm.cell_result(self.B1, 'DONE', real, 't')[1]['result'], 'FAIL')


class SshRule(unittest.TestCase):
    """laptop_run.run_ssh: a refused connection waits 5 minutes per try; a command that ran is never repeated. The
    matrix's ssh calls go through it with laptop_run's options; each pair has its own build folder on the second PC."""
    def test_refused_then_up(self):
        import subprocess
        import laptop_run
        refused = subprocess.CompletedProcess([], 255, b'', b'Connection timed out during banner exchange\r\n')
        ran = subprocess.CompletedProcess([], 1, b'out', b'some error')
        waits = []
        with mock.patch.object(laptop_run.subprocess, 'run', side_effect=[refused, refused, ran]) as run:
            p = laptop_run.run_ssh(['ssh', 'h', 'cmd'], 30, wait=waits.append)
        self.assertIs(p, ran)
        self.assertEqual(waits, [300, 300])
        self.assertEqual(run.call_args.kwargs['timeout'], 120)          # no wrapper under 120 s
        with mock.patch.object(laptop_run.subprocess, 'run', side_effect=[ran]) as run:
            self.assertIs(laptop_run.run_ssh(['ssh', 'h', 'cmd'], 600, wait=waits.append), ran)
        self.assertEqual(run.call_count, 1)
        self.assertIn('ConnectTimeout=90', laptop_run.SSH_OPTS)
        with mock.patch.object(laptop_run, 'machine_config', return_value={'host': 'user@pc'}):
            cmd = fm.ssh_cmd()
        self.assertIn('ConnectTimeout=90', cmd)
        self.assertEqual(cmd[-1], 'user@pc')

    def test_remote_cmd_goes_through_run_ssh_and_logs(self):
        import subprocess
        import laptop_run
        ran = subprocess.CompletedProcess([], 0, b'driver log text', b'')
        with tempfile.TemporaryDirectory() as d, \
                mock.patch.object(laptop_run, 'machine_config', return_value={'host': 'user@pc'}), \
                mock.patch.object(laptop_run, 'run_ssh', return_value=ran) as run:
            log = Path(d) / 'log.txt'
            self.assertEqual(fm.remote_cmd('type x', log), 'driver log text')
            self.assertEqual(run.call_args.args[0][-2:], ['user@pc', 'type x'])
            self.assertIn('driver log text', log.read_text(encoding='utf-8'))

    def test_each_pair_has_its_own_build_folder(self):
        with mock.patch.object(fm, 'PAIR_NAME', 'mx2'):
            self.assertEqual(fm.remote_name({'commit': '0123456789abcdef'}), 'fm-0123456789-mx2')


class RealKeyRule(unittest.TestCase):
    """A real key press on the second PC is RIG (its console is locked); on a MAIN-PC pair (FM_MAIN: MACHINE 'main') it
    is scored."""
    def test_main_scores_the_key_and_second_is_rig(self):
        cell = next(c for c in fm.CELLS if c[0] == 'B2')
        twin = cell[:3] + (fm.INPUT['B2'][0], fm.INPUT['B2'][1]) + cell[5:]
        checks = [('key_choice', 'ok', 'player 1: the wares menu', 1), ('key_choice', 'FAIL', 'player 2: no wares menu', 2)]
        self.assertEqual(fm.input_result(twin, 'DONE', checks, 't', machine='second')[2]['result'], 'RIG')
        self.assertEqual(fm.input_result(twin, 'DONE', checks, 't', machine='main')[2]['result'], 'FAIL')


class SyncEnd(unittest.TestCase):
    """action_tests.sync_check with the relay-end rule: records after the relay's last released tick are not scored."""
    def run_check(self, differ_at, relay_last):
        import action_tests
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            for k in (1, 2):
                rows = ['[X4LAN] NATIVE_GATE DIGEST_PARTS tick=%d pilot=%s world=w input=i hash=h%d' % (t, 'p%d' % (t * k if t in differ_at else t), t)
                        for t in range(1, 11)]
                (d / ('c%d.log' % k)).write_text('\n'.join(rows) + '\n', encoding='utf-8')
            (d / 'relay.log').write_text(''.join('NATIVE_GATE tick=%d failure=none done=False\n' % t for t in range(1, relay_last + 1)), encoding='utf-8')
            got, notes = [], []

            def check(name, ok, detail):
                got.append((name, ok, detail))
            check.note = lambda name, detail: notes.append((name, detail))
            action_tests.sync_check(check, [d / 'c1.log', d / 'c2.log'], d)
            return got[0], notes

    def test_after_the_end_is_listed_not_scored(self):
        (name, ok, detail), notes = self.run_check({9, 10}, 8)
        self.assertTrue(ok, detail)
        self.assertIn('to tick 8', detail)
        self.assertEqual(notes, [('after end', "ticks 9..10 logged after the relay's last released tick 8: not scored; they differ in pilot")])

    def test_a_difference_before_the_end_fails(self):
        (name, ok, detail), notes = self.run_check({8}, 8)
        self.assertFalse(ok)
        self.assertIn('pilot differs at 1 ticks from tick 8', detail)


if __name__ == '__main__':
    unittest.main()
