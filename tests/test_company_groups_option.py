"""Groups of players in one company (split companies, item 'each group of players', 15 Dec): build_play_overlay.py
--companies K=J[,...] lets slot K play in the company of the earlier slot J; native_gate_players.py --company K=J puts it
into the identity plan (one company per group: one faction step, one start kit, relation rows between companies only);
the recipe keeps it for joiners. Synthetic files and fakes only: no X4, no relay."""
import argparse
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tools/dev'))
sys.path.insert(0, str(ROOT / 'tests'))
import build_play_overlay  # noqa: E402
import native_gate_player_identity as identity  # noqa: E402
import native_gate_players  # noqa: E402
import netplay_fakes as fakes  # noqa: E402
from test_seta_rule_option import fake_step_into  # noqa: E402


class OverlayGroups(unittest.TestCase):
    def build(self, *extra):
        calls = []
        with tempfile.TemporaryDirectory() as d, mock.patch.object(build_play_overlay, 'step', fake_step_into(calls)):
            snap = Path(d) / 'save_009.xml.gz'
            snap.write_bytes(b'save')
            build_play_overlay.main(['--snapshot', str(snap), '--gate-dll', str(snap), '--out', str(Path(d) / 'ov'),
                                     '--players', '3', *extra])
            players = dict(calls)['players']
            joins = [players[i + 1] for i, a in enumerate(players) if a == '--company']
            return joins, build_play_overlay.read_recipe(Path(d) / 'ov')

    def test_every_player_has_an_own_company_by_default(self):
        joins, recipe = self.build('--mode', 'factions')
        self.assertEqual(joins, [])
        self.assertNotIn('companies', recipe)

    def test_a_group_goes_to_the_plan_and_the_recipe(self):
        joins, recipe = self.build('--mode', 'factions', '--companies', '3=2')
        self.assertEqual((joins, recipe['companies']), (['3=2'], '3=2'))

    def test_refused_forms(self):
        for bad in ('2=3', '3=3', '4=1', '3=1,3=2', 'x'):
            with self.subTest(bad=bad), self.assertRaisesRegex(SystemExit, '--companies'):
                self.build('--mode', 'factions', '--companies', bad)
        with self.assertRaisesRegex(SystemExit, 'factions mode only'):
            self.build('--companies', '3=2')

    def test_a_joiner_rebuilds_with_the_sessions_groups(self):
        recipe = fakes.recipe_for(3, 'a' * 64, 'b' * 64)
        recipe.update(mode='factions', relations='allied', companies='3=1', open=[3], join_mode='report')
        cmd = build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None)
        self.assertEqual(cmd[cmd.index('--companies') + 1], '3=1')
        del recipe['companies']
        self.assertNotIn('--companies', build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None))


class PlayersGroups(unittest.TestCase):
    def test_the_company_option_reaches_the_plan(self):
        self.assertEqual(native_gate_players.company_join('3=2'), (3, 2))
        for bad in ('2=3', '2=2', '3-2'):
            with self.subTest(bad=bad), self.assertRaises(argparse.ArgumentTypeError):
                native_gate_players.company_join(bad)
        plan = identity.build_plan(3, 'factions', relation='allied', companies={3: 2})
        self.assertEqual([s['faction'] for s in plan['slots']], ['player', 'x4lan_player2', 'x4lan_player2'])
        self.assertEqual(plan['relations'], [{'a': 1, 'b': 2, 'relation': 'allied'}])
        # slot 2 in the player's company (the host's group): one company left, no relation rows
        plan = identity.build_plan(3, 'factions', companies={2: 1})
        self.assertEqual([s['faction'] for s in plan['slots']], ['player', 'player', 'x4lan_player3'])
        self.assertEqual([(r['a'], r['b']) for r in plan['relations']], [(1, 3)])

    def test_a_members_kit_is_dropped(self):
        kits = [{'slot': 2, 'gamestart': 'x4ep1_gamestart_tutorial1', 'money': 5},
                {'slot': 3, 'gamestart': 'x4ep1_gamestart_tutorial1', 'money': 7}]
        plan = identity.build_plan(3, 'factions', companies={3: 2}, kits=kits)
        self.assertEqual([k['slot'] for k in plan['kits']], [2])
        P = identity.validate(plan)
        wallets = [s for s in identity.steps(P) if s['step'] == 'wallet']
        self.assertEqual([s['slot'] for s in wallets], [2])


if __name__ == '__main__':
    unittest.main()
