"""Own companies' relations as a session option (split companies D1, 15 Dec): build_play_overlay.py --relations puts the
relation between every two players' companies into the identity plan (native_gate_players.py --relations) and the
recipe, allied (friendly) by default in factions mode; every client, joiner and continued game rebuilds with the
recipe's rule (an older factions recipe: neutral, what it was built with); the HOST request carries
relations=friendly|neutral|hostile; a hosted session's overlay is built again for another rule
(netkit.session_with_relations). Synthetic files and fakes only: no X4, no relay."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tools/dev'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import netkit, netplay, resume  # noqa: E402
import build_play_overlay  # noqa: E402
import netplay_fakes as fakes  # noqa: E402
from test_seta_rule_option import fake_step_into  # noqa: E402


class OverlayRule(unittest.TestCase):
    def build(self, *extra):
        calls = []
        with tempfile.TemporaryDirectory() as d, mock.patch.object(build_play_overlay, 'step', fake_step_into(calls)):
            snap = Path(d) / 'save_009.xml.gz'
            snap.write_bytes(b'save')
            build_play_overlay.main(['--snapshot', str(snap), '--gate-dll', str(snap), '--out', str(Path(d) / 'ov'),
                                     '--players', '3', *extra])
            players = dict(calls)['players']
            rule = players[players.index('--relations') + 1] if '--relations' in players else None
            return rule, build_play_overlay.read_recipe(Path(d) / 'ov')

    def test_factions_are_allied_by_default_and_take_the_hosts_rule(self):
        rule, recipe = self.build('--mode', 'factions')
        self.assertEqual((rule, recipe['relations']), ('allied', 'allied'))
        for chosen in ('neutral', 'hostile'):
            rule, recipe = self.build('--mode', 'factions', '--relations', chosen)
            self.assertEqual((rule, recipe['relations']), (chosen, chosen))

    def test_coop_has_no_relations(self):
        rule, recipe = self.build()
        self.assertIsNone(rule)
        self.assertNotIn('relations', recipe)
        with self.assertRaisesRegex(SystemExit, 'factions mode only'):
            self.build('--relations', 'hostile')

    def test_a_joiner_rebuilds_with_the_sessions_rule_and_an_older_recipe_stays_neutral(self):
        recipe = fakes.recipe_for(3, 'a' * 64, 'b' * 64)
        recipe.update(mode='factions', relations='hostile', open=[3], join_mode='report')
        cmd = build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None)
        self.assertEqual(cmd[cmd.index('--relations') + 1], 'hostile')
        del recipe['relations']
        cmd = build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None)
        self.assertEqual(cmd[cmd.index('--relations') + 1], 'neutral')
        recipe['mode'] = 'coop'
        self.assertNotIn('--relations', build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None))
        for bad in (dict(recipe, relations='allied'), dict(recipe, mode='factions', relations='friendly')):   # coop / a word
            with tempfile.TemporaryDirectory() as d:
                (Path(d) / build_play_overlay.RECIPE).write_text(json.dumps(dict(bad, kind=build_play_overlay.RECIPE_KIND,
                                                                                 version=build_play_overlay.RECIPE_VERSION)))
                with self.assertRaisesRegex(SystemExit, 'not a play recipe'):
                    build_play_overlay.read_recipe(Path(d))

    def test_a_continued_game_keeps_its_rule(self):
        recipe = dict(fakes.recipe_for(2, 'a' * 64, 'b' * 64), mode='factions', relations='hostile')
        cmd = resume.overlay_command(recipe, 'save', 'session.json', 'dll', 'out')
        self.assertEqual(cmd[cmd.index('--relations') + 1], 'hostile')
        del recipe['relations']
        cmd = resume.overlay_command(recipe, 'save', 'session.json', 'dll', 'out')
        self.assertEqual(cmd[cmd.index('--relations') + 1], 'neutral')
        self.assertNotIn('--relations', resume.overlay_command(dict(recipe, mode='coop'), 'save', 'session.json', 'dll', 'out'))


class HostRequest(unittest.TestCase):
    def test_the_host_request_carries_the_rule_with_own_companies_only(self):
        for text in ('HOST|1|3|Game|company=own|seta=majority|relations=hostile',
                     'HOST|1|3|Game|relations=hostile|company=own|seta=majority',
                     'HOST|1|3|Game|seta=majority|relations=hostile|company=own'):
            r = netplay.parse_request(text)
            self.assertEqual((r.mode, r.seta, r.relations, r.name), ('factions', 'majority', 'hostile', 'Game'), text)
        self.assertEqual(netplay.parse_request('HOST|0|2|Game|company=own').relations, '')   # the default: friendly
        self.assertIsNone(netplay.parse_request('HOST|0|2|Game|relations=hostile'))         # coop: one company
        self.assertIsNone(netplay.parse_request('HOST|0|2|Game|company=shared|relations=neutral'))
        r = netplay.Request('HOST', players=2, name='G', mode='factions', relations='neutral')
        self.assertEqual(netplay.request_text(r), 'HOST|0|2|G|company=own|relations=neutral')
        self.assertEqual(netplay.parse_request(netplay.request_text(r)), r)
        self.assertIn(' relations=neutral ', netplay.describe(r))


class SessionRule(unittest.TestCase):
    def test_the_recipe_holds_a_known_rule_in_factions_only(self):
        base = dict(fakes.recipe_for(2, 'a' * 64, 'b' * 64), mode='factions')
        for rule in netkit.RELATION_RULES:
            netkit.validate_recipe(dict(base, relations=rule))
        for bad in (dict(base, relations='friendly'), dict(base, mode='coop', relations='allied')):
            with self.assertRaisesRegex(netkit.KitError, 'refused: relations'):
                netkit.validate_recipe(bad)
        self.assertEqual(netkit.session_relations(base), 'neutral')   # an older recipe
        args = netkit.overlay_arguments(dict(base, relations='allied'), 'save', 'dll', 'out')
        self.assertEqual(args[args.index('--relations') + 1], 'allied')
        args = netkit.overlay_arguments(base, 'save', 'dll', 'out')
        self.assertEqual(args[args.index('--relations') + 1], 'neutral')
        self.assertNotIn('--relations', netkit.overlay_arguments(dict(base, mode='coop'), 'save', 'dll', 'out'))

    def test_a_hosted_session_is_built_again_for_another_rule(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            overlay, save = folder / 'overlay', folder / 'session-save.xml.gz'
            overlay.mkdir()
            save.write_bytes(b'save')
            recipe = dict(fakes.recipe_for(2, 'a' * 64, 'b' * 64), mode='factions', relations='allied')
            (overlay / netkit.RECIPE).write_text(json.dumps(recipe))
            files = netkit.session_of_overlay(overlay, save)
            kit = mock.Mock(gate_dll=folder / 'gate.dll')
            runs = []

            def run(command, **kw):
                runs.append(command)
                out = Path(command[command.index('--out') + 1])
                out.mkdir()
                (out / netkit.RECIPE).write_text(json.dumps(dict(recipe, relations=command[command.index('--relations') + 1])))
                return mock.Mock(returncode=0, stdout='', stderr='')
            self.assertIs(netkit.session_with_relations(kit, files, '', run=run), files)          # the session's own
            self.assertIs(netkit.session_with_relations(kit, files, 'friendly', run=run), files)  # what it has
            self.assertFalse(runs)
            again = netkit.session_with_relations(kit, files, 'hostile', log=lambda *a: None, run=run)
            self.assertEqual(len(runs), 1)
            self.assertEqual(again.recipe['relations'], 'hostile')
            with self.assertRaisesRegex(netkit.KitError, 'no such rule'):
                netkit.session_with_relations(kit, again, 'war', run=run)
            coop = dict(recipe, mode='coop')
            del coop['relations']
            (overlay / netkit.RECIPE).write_text(json.dumps(coop))
            files = netkit.session_of_overlay(overlay, save)
            self.assertIs(netkit.session_with_relations(kit, files, 'hostile', run=run), files)   # coop: left as it is
            self.assertEqual(len(runs), 1)


if __name__ == '__main__':
    unittest.main()
