"""perf_far.py (what the players' surroundings cost) and the perffar scenario's plans (action_tests.py).

Synthetic: made-up log rows and a made-up relay record; no X4. What a run of the real game costs is shown by a live run
(action_tests.py run perffar, then perf_far.py report), not here."""
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import action_tests  # noqa: E402
import perf_far as pf  # noqa: E402


def row(kind, text, stamp='1.00'):
    return '[=ERROR=] %s [X4LAN] NATIVE_GATE %s %s\n' % (stamp, kind, text)


def levels(**at):
    out = [0] * 12
    for k, v in at.items():
        out[int(k[1:])] = v
    return '/'.join(map(str, out))


def client_log(folder, k, high=3, stop_reason=1, local=5, ticks=600):
    """A client's log: ticks at 30 ms of simulation and 3 ms before it; a sampler row and a census count every 300."""
    path = Path(folder)/('client%d' % k)/'engine-output.log'
    path.parent.mkdir(parents=True)
    with open(path, 'w', encoding='utf-8') as f:
        for t in range(1, ticks + 1):
            f.write(row('FRAME_TIMING', 'tick=%d sim_us=30000 pre_us=3000 wait_us=500 frame_us=34000' % t))
        for t, step, ai in ((300, 1000, 100), (600, 3000, 600), (900, 4000, 700))[:ticks // 300]:
            f.write(row('SAMPLE_PROFILE_AT', 'tick=%d samples=%d step=%d' % (t, step * 2, step)))
            f.write(row('SAMPLE_PROFILE_ROW_AT', 'tick=%d kind=mark label=ai_director step=%d' % (t, ai)))
            f.write(row('ATTENTION_CENSUS', 'tick=%d armed=1 every=300 at=%d runs=1 total=10 levels=%s classes=2 sectors=1 pairs=1' % (
                t, t, levels(l2=7, l7=high))))
            f.write(row('ATTENTION_CENSUS_ROW', 'tick=%d kind=class vt=7000 levels=%s' % (t, levels(l2=7, l7=high))))
            f.write(row('ATTENTION_CENSUS_ROW', 'tick=%d kind=class vt=7100 levels=%s' % (t, levels(l7=local))))
            f.write(row('ATTENTION_CENSUS_ROW', 'tick=%d kind=sector id=00000000000000aa rt=100 levels=%s' % (t, levels(l5=1, l7=high))))
            f.write(row('ATTENTION_CENSUS_ROW', 'tick=%d kind=pair vt=7000 rt=100 high=0/0/%d/0/0/0/0' % (t, high)))
            f.write(row('REGION_PASS', 'tick=%d mode=sync joins=%d busy=%d wait_us=0 max_wait_us=0 total_wait_us=%d' % (t, t, t // 2, t * 2000)))
        f.write(row('STOP', 'slot=p%d completed=%d reason=%d restored=1' % (k, ticks, stop_reason)))
    return path


class LogTest(unittest.TestCase):
    def test_a_window_gives_the_step_its_parts_and_the_marks_in_ms(self):
        with tempfile.TemporaryDirectory() as folder:
            log = pf.read_log(client_log(folder, 1))
        self.assertEqual(len(log['timing']), 600)
        self.assertEqual(log['stops'], [])                      # reason 1: the relay ended the session, no finding
        w = pf.window(log, 300, 600)
        self.assertAlmostEqual(w['sim_ms'], 30.0)
        self.assertAlmostEqual(w['pre_ms'], 3.0)
        self.assertAlmostEqual(w['step_ms'], 33.0)
        self.assertEqual((w['step_p99_ms'], w['step_max_ms'], w['over_50'], w['over_100']), (33.0, 33.0, 0, 0))
        log['timing'][450] = (120000, 3000, 0, 0)               # one long step: in the max and the worst list, not in p99
        w = pf.window(log, 300, 600)
        self.assertEqual((w['step_p99_ms'], w['step_max_ms'], w['over_50'], w['over_100'], w['worst'][0]), (33.0, 123.0, 1, 1, (450, 123.0)))
        del log['timing'][450]
        w = pf.window(log, 300, 600)
        self.assertEqual(w['samples'], 2000)
        self.assertAlmostEqual(w['marks_ms']['ai_director'], 500 / 2000 * 30.0)   # the mark's share of the samples in a step
        self.assertEqual(w['census_tick'], 600)
        self.assertAlmostEqual(w['region_pass']['join_ms'], 2.0)
        self.assertEqual((w['region_pass']['max_ms'], w['region_pass']['max_rose']), (0.0, False))

    def test_a_stop_for_a_reason_is_kept(self):
        with tempfile.TemporaryDirectory() as folder:
            log = pf.read_log(client_log(folder, 1, stop_reason=91))
        self.assertEqual(len(log['stops']), 1)
        self.assertIn('reason=91', log['stops'][0])


class ReportTest(unittest.TestCase):
    def run_of(self, folder, highs):
        for k, high in highs.items():
            client_log(folder, k, high=high, local=5 + k, ticks=900)       # each client's own picture differs
        with open(Path(folder)/'native-inputs.jsonl', 'w', encoding='utf-8') as f:
            for t in range(1, 901):
                f.write('{"tick":%d,"released_at":%.3f}\n' % (t, 100 + t / 25))
        return pf.report(folder, phases=(('A', 0, 900, 'all of it'),), census_every=300)

    def test_equal_census_and_ticks_per_second(self):
        with tempfile.TemporaryDirectory() as folder:
            r = self.run_of(folder, {1: 3, 2: 3})
        self.assertEqual((r['clients'], r['last_tick'], r['census_ticks']), (2, 900, 3))
        # without the executable the classes have no names: the clients' own classes cannot be told apart
        self.assertFalse(r['census_named'])
        self.assertTrue(all(name == '7100' for _, _, name in r['census_differ']))
        phase = r['phases'][0]
        self.assertAlmostEqual(phase['tps'], 25.0, places=3)
        self.assertAlmostEqual(phase['clients'][1]['step_ms'], 33.0)
        self.assertEqual(phase['clients'][2]['census']['high'], 3)

    def test_a_simulation_class_that_differs_is_named(self):
        with tempfile.TemporaryDirectory() as folder:
            r = self.run_of(folder, {1: 3, 2: 4})
        self.assertIn((300, 2, '7000'), r['census_differ'])


class PlanTest(unittest.TestCase):
    def args(self, **more):
        return SimpleNamespace(trade_station='1cce6', quiet_sector='cluster_31_sector001_macro', battle_sector='cluster_42_sector002_macro',
                               home_sector='cluster_101_sector001_macro', snapshot=None, **more)

    def tearDown(self):
        action_tests.set_players(2)

    def shared(self, plan):
        return [[e for e in client if e[1] in ('hostile', 'slot_near')] for client in plan]

    def test_the_rows_every_client_runs_are_in_player_1s_plan_only(self):
        for n in (2, 3):
            action_tests.set_players(n)
            plan = action_tests.PerfFar.plan(self.args(open=None))
            rows = self.shared(plan)
            self.assertTrue(all(not r for r in rows[1:]), n)            # a relayed row in every plan would run once per client
            battle = [e for e in rows[0] if e[1] == 'hostile' and e[7] > 0]
            self.assertEqual(sum(e[7] for e in battle), 31)
            self.assertEqual({e[2] for e in battle}, {3 if n == 3 else 1})
            floors = {e[2] for e in rows[0] if e[1] == 'hostile' and e[7] == 0 and e[10] == 60}
            self.assertEqual(floors, set(range(1, n + 1)))             # every hull has a floor: nobody dies and comes back at the start
            near = [e for e in rows[0] if e[1] == 'slot_near']
            self.assertEqual({e[2] for e in near}, set(range(1, n + 1)) - {3 if n == 3 else 1})
            for client in plan:
                self.assertEqual(sum(1 for e in client if e[1] == 'chain'), 1)
            # Lua values only: the overlay builder writes the plan as a Lua table
            self.assertTrue(all(v is not None for client in plan for e in client for v in e))

    def test_an_open_slot_3_keeps_the_battle_and_nobody_gathers_there(self):
        action_tests.set_players(3)
        a = self.args(open=3)
        self.assertEqual(action_tests.PerfFar.overlay_args(a), ['--open', '3'])
        rows = self.shared(action_tests.PerfFar.plan(a))[0]
        self.assertEqual({e[2] for e in rows if e[1] == 'hostile' and e[7] > 0}, {3})    # the battle around the slot nobody is at
        near = [e for e in rows if e[1] == 'slot_near']
        self.assertEqual([(e[2], e[3]) for e in near], [(2, 1)])                          # player 2 to player 1; slot 3 stays

    def test_the_hot_join_form_moves_player_1_away_and_nothing_else(self):
        action_tests.set_players(2)
        a = self.args(open=2)
        self.assertEqual(action_tests.PerfFar.overlay_args(a), ['--open', '2'])
        rows = self.shared(action_tests.PerfFar.plan(a))
        self.assertEqual(rows[1], [])
        self.assertEqual([(e[0], e[2], e[7], e[9]) for e in rows[0]], [(300, 1, 0, 'cluster_31_sector001_macro')])

    def test_open_needs_the_matching_session_size(self):
        action_tests.set_players(2)
        with self.assertRaises(SystemExit):
            action_tests.PerfFar.overlay_args(self.args(open=3))
        self.assertEqual(action_tests.PerfFar.overlay_args(self.args(open=None)), [])


class HighwayBenchmarkTest(unittest.TestCase):
    def tearDown(self):
        action_tests.set_players(2)

    def test_perfhw_is_highway_laps_with_the_measurement_armed(self):
        hw, laps = action_tests.SCENARIOS['perfhw'], action_tests.SCENARIOS['highway_laps']
        for key in ('native_gate_frame_timing=true', 'native_gate_attention_census=150', 'native_gate_sample_profile=2'):
            self.assertIn(key, hw.sets)
        self.assertEqual(len({x.split('=')[0] for x in hw.sets}), len(hw.sets))      # no key twice
        self.assertEqual(hw.minutes, laps.minutes)                                    # the 20-minute rule is highway_laps'
        for n in (2, 3):
            action_tests.set_players(n)
            a = SimpleNamespace(laps=1, p1_rides=False, minutes=None)
            self.assertEqual(hw.plan(a), laps.plan(a))
            riders = [k for k in range(1, n + 1) if hw.route(k, a)]
            self.assertEqual(riders, list(range(2, n + 1)))                            # player 1 waits in another sector


if __name__ == '__main__':
    unittest.main()
