"""tools/dev/native_gate_ui_replay_plans.py: the per-client plans read from their Lua text and the check every plan goes
through before an overlay is built (tools/build_play_overlay.py): a canonical op (a fixture that changes the simulation)
in every client's plan, at the same tick, with the same arguments. 28 Nov: each slot's dock_kit in its own client's plan
only parted the clients at tick 2041 (X4's landing check found the docking computer on one client's copy of the ship)."""
import contextlib
import io
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(DEV))
sys.path.insert(0, str(DEV / 'showcase'))
import native_gate_ui_replay_plans as plans  # noqa: E402

WHARF = '00000000000434b1'


class Parse(unittest.TestCase):
    def test_lua_values_the_builders_write(self):
        self.assertEqual(plans.parse_lua("{{30,'dock_kit',1},{60,\"x\",-2.5,true,false,nil,{1,{}}}}"),
                         [[30, 'dock_kit', 1], [60, 'x', -2.5, True, False, None, [1, []]]])
        self.assertEqual(plans.parse_lua("{ {0x10 , 'a\\'b' } ; }"), [[16, "a'b"]])
        for bad in ("{{1,2}", "{'x}", "{1} 2", "{@}"):
            with self.assertRaises(plans.PlanError):
                plans.parse_lua(bad)

    def test_the_canonical_ops_are_the_cores(self):
        names = plans.canonical_ops()
        self.assertIn('dock_kit', names)
        self.assertIn('wallet', names)
        self.assertNotIn('dock_station', names)
        with self.assertRaises(plans.PlanError):
            plans.canonical_ops('K.SCOPED={a=true}')


class Check(unittest.TestCase):
    def test_a_fixture_in_one_clients_plan_only_is_refused_by_name(self):
        # the p2hw plan of 28 Nov: each slot's docking computer in its own client's plan
        text = ("{{{30,'dock_kit',1},{60,'dock_station','%s',13000}},{{30,'dock_kit',2},{105,'dock_station','%s',13000}}}"
                % (WHARF, WHARF))
        with self.assertRaises(plans.PlanError) as refused:
            plans.check_text(text)
        message = str(refused.exception)
        self.assertIn("canonical op 'dock_kit' at tick 30 with [1] is in client 1's plan but not in client 2's", message)
        self.assertIn("canonical op 'dock_kit' at tick 30 with [2] is in client 2's plan but not in client 1's", message)

    def test_every_client_holding_every_fixture_passes(self):
        kit = "{30,'dock_kit',1},{30,'dock_kit',2},{40,'wallet',5000000}"
        plans.check_text("{{%s,{60,'dock_station','%s',13000}},{%s,{105,'dock_station','%s',13000}}}" % (kit, WHARF, kit, WHARF))
        plans.check_text("{{{30,'dock_kit',1}}}")          # one client: nothing to compare
        plans.check_text("{}")

    def test_another_tick_other_arguments_a_duplicate_or_a_third_client_without_it(self):
        for text in ("{{{30,'dock_kit',1}},{{31,'dock_kit',1}}}",            # another tick
                     "{{{40,'wallet',1000}},{{40,'wallet',2000}}}",           # other arguments
                     "{{{30,'dock_kit',1},{30,'dock_kit',1}},{{30,'dock_kit',1}}}",   # twice in one plan
                     "{{{30,'dock_kit',1}},{{30,'dock_kit',1}},{}}"):         # client 3 has none
            with self.assertRaises(plans.PlanError, msg=text):
                plans.check_text(text)
        with self.assertRaises(plans.PlanError) as refused:
            plans.check_text("{{{30,'dock_kit',1}},{{30,'dock_kit',1}},{}}")
        self.assertIn("in client 1,2's plan but not in client 3's", str(refused.exception))

    def test_ops_that_are_no_fixture_may_differ(self):
        plans.check_text("{{{30,'dock_kit',1},{60,'dock_station','a',1},{70,'input','action',277,0}},{{30,'dock_kit',1},{90,'ship_look',2}}}")

    def test_a_reading_round_with_a_fixture_inside_counts_whole(self):
        same = "{120,'every',30,600,{{'dock_kit',1},{'ship_look',1}}}"
        plans.check_text("{{%s},{%s}}" % (same, same))
        with self.assertRaises(plans.PlanError):
            plans.check_text("{{%s},{}}" % same)
        plans.check_text("{{{120,'every',30,600,{{'ship_look',1}}}},{}}")   # readings only: no fixture

    def test_the_builds_set_items(self):
        plans.check_sets(['native_gate_digest_parts={1,90000}', "native_gate_ui_replay_script={{{30,'dock_kit',1}},{{30,'dock_kit',1}}}"])
        with self.assertRaises(plans.PlanError):
            plans.check_sets(["native_gate_ui_replay_script = {{{30,'dock_kit',1}},{}}"])
        plans.check_sets(['native_gate_ui_replay_scripts={{{30,"dock_kit",1}},{}}'])   # another key

    def test_the_overlay_builder_checks_before_anything_is_built(self):
        source = (ROOT / 'tools/build_play_overlay.py').read_text(encoding='utf-8')
        at = source.index('replay_plans.check_sets(sets)')
        self.assertIn('raise SystemExit(str(e))', source[at:at + 200])
        main = source.index('def main(')
        self.assertLess(main, at)
        self.assertLess(at, source.index("step('base'", main))   # before the first build step


class ExistingPlans(unittest.TestCase):
    """Every plan builder of the tree writes plans the check passes."""

    def test_action_tests_scenarios(self):
        import action_tests
        for name in sorted(action_tests.SCENARIOS):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                action_tests.main(['plan', name])
            plans.check_text(out.getvalue().strip())

    def test_station_walk_scenarios(self):
        import station_walk_test
        for name in sorted(station_walk_test.SCENARIOS):
            plans.check_text(station_walk_test.plan(name))

    def test_station_build_mission_matrix_and_the_death_check(self):
        import station_build_test, station_walk_test, mission_matrix, release_check
        for mode in ('coop', 'factions'):   # its plans go through station_walk_test's lua
            plans.check_text(station_walk_test.lua(station_build_test.plan(10, mode)))
        for players in (2, 3):
            made, _ = mission_matrix.plans(list(mission_matrix.TYPES), players)
            plans.check_text(mission_matrix.lua(made))
        plans.check_text(release_check.lua([release_check.death_plan(k, 2) for k in (1, 2)]))

    def test_showcase_takes(self):
        import plans as takes   # tools/dev/showcase/plans.py
        import take
        for name, made in sorted(takes.TAKES.items()):
            plans.check_text(take.lua(made()['plan']))


if __name__ == '__main__':
    unittest.main()
