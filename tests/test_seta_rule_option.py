"""SETA by vote, the host's rule as a session option (docs/SETA.md): build_play_overlay.py --seta writes it into the overlay's
config and recipe, every client and joiner rebuilds with it, the HOST request carries it, a hosted session's overlay is
built again for another rule (netkit.session_with_seta). Synthetic files and fakes only: no X4, no relay."""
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
from lockstep.launcher import netkit, netplay  # noqa: E402
import build_play_overlay  # noqa: E402
import netplay_fakes as fakes  # noqa: E402


def fake_step_into(calls):
    def fake_step(name, cmd):
        calls.append((name, [str(c) for c in cmd]))
        if name == 'players':
            out = Path(cmd[cmd.index('--out') + 1])
            (out / 'native').mkdir(parents=True)
            (out / 'native/x4lan_gate_64.dll').write_bytes(b'gate')
            (out / 'ui').mkdir()
            (out / 'ui/config.lua.append').write_text('X4LAN_CONFIG.enabled = true\n')
        return 'ok'
    return fake_step


class OverlayRule(unittest.TestCase):
    def build(self, *extra):
        calls = []
        with tempfile.TemporaryDirectory() as d, mock.patch.object(build_play_overlay, 'step', fake_step_into(calls)):
            snap = Path(d) / 'save_009.xml.gz'
            snap.write_bytes(b'save')
            build_play_overlay.main(['--snapshot', str(snap), '--gate-dll', str(snap), '--out', str(Path(d) / 'ov'),
                                     '--players', '3', *extra])
            players = dict(calls)['players']
            sets = [players[i + 1] for i, a in enumerate(players) if a == '--set']
            return sets, build_play_overlay.read_recipe(Path(d) / 'ov')

    def test_the_rule_reaches_the_config_and_the_recipe(self):
        sets, recipe = self.build('--seta', 'majority')
        self.assertIn("native_gate_seta='majority'", sets)
        self.assertEqual(recipe['seta'], 'majority')
        sets, recipe = self.build()            # the default: all, no line of its own (the defaults table's value)
        self.assertFalse([s for s in sets if s.startswith('native_gate_seta')])
        self.assertEqual(recipe['seta'], 'all')
        sets, recipe = self.build('--seta', 'off')
        self.assertEqual([s for s in sets if s.startswith('native_gate_seta')], ['native_gate_seta=false'])   # unarmed
        sets, recipe = self.build('--seta', 'host')
        self.assertIn("native_gate_seta='host'", sets)

    def test_linux_pcs_have_no_seta_and_one_source_for_the_rule(self):
        sets, recipe = self.build('--mixed-platform', '--save-every', '0')
        self.assertEqual([s for s in sets if s.startswith('native_gate_seta')], ['native_gate_seta=false'])
        self.assertEqual(recipe['seta'], 'off')
        with self.assertRaisesRegex(SystemExit, 'Linux gate has no SETA'):
            self.build('--mixed-platform', '--save-every', '0', '--seta', 'all')
        with self.assertRaisesRegex(SystemExit, 'give the rule once'):
            self.build('--seta', 'all', '--set', "native_gate_seta='host'")
        sets, recipe = self.build('--set', "native_gate_seta='host'")   # an older caller's own line: kept, no recipe rule
        self.assertIn("native_gate_seta='host'", sets)
        self.assertNotIn('seta', recipe)

    def test_a_joiner_rebuilds_with_the_sessions_rule(self):
        recipe = fakes.recipe_for(3, 'a' * 64, 'b' * 64)
        recipe.update(seta='host', open=[3], join_mode='report')
        cmd = build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None)
        self.assertEqual(cmd[cmd.index('--seta') + 1], 'host')
        del recipe['seta']
        self.assertNotIn('--seta', build_play_overlay.joiner_command(recipe, 'save', 'dll', 'out', None, None))
        recipe['seta'] = 'x'
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / build_play_overlay.RECIPE).write_text(json.dumps(dict(recipe, kind=build_play_overlay.RECIPE_KIND,
                                                                             version=build_play_overlay.RECIPE_VERSION)))
            with self.assertRaisesRegex(SystemExit, 'not a play recipe'):
                build_play_overlay.read_recipe(Path(d))


class HostRequest(unittest.TestCase):
    def test_the_host_request_carries_the_rule_in_either_order(self):
        for text in ('HOST|1|3|Game|company=own|seta=majority', 'HOST|1|3|Game|seta=majority|company=own'):
            r = netplay.parse_request(text)
            self.assertEqual((r.mode, r.seta, r.name), ('factions', 'majority', 'Game'), text)
        r = netplay.parse_request('HOST|0|2|Game|x4ep1_gamestart_terran1|seta=host')
        self.assertEqual((r.start, r.seta, r.mode), ('x4ep1_gamestart_terran1', 'host', ''))
        self.assertEqual(netplay.parse_request('HOST|0|2|Game').seta, '')
        self.assertEqual(netplay.parse_request('HOST|0|2|Game|seta=fast').name, 'Gameseta=fast')   # not a rule: the name's text (cleaned)
        r = netplay.Request('HOST', players=2, name='G', mode='coop', seta='off')
        self.assertEqual(netplay.request_text(r), 'HOST|0|2|G|company=shared|seta=off')
        self.assertEqual(netplay.parse_request(netplay.request_text(r)), r)
        self.assertIn(' seta=off ', netplay.describe(r))
        self.assertNotIn('seta', netplay.describe(netplay.Request('HOST', players=2, name='G')))


class SessionRule(unittest.TestCase):
    def test_the_recipe_holds_a_known_rule_and_linux_only_off(self):
        base = fakes.recipe_for(2, 'a' * 64, 'b' * 64)
        for rule in netkit.SETA_RULES:
            netkit.validate_recipe(dict(base, seta=rule))
        for bad in (dict(base, seta='fast'), dict(base, seta='all', mixed_platform=True)):
            with self.assertRaisesRegex(netkit.KitError, 'refused: seta'):
                netkit.validate_recipe(bad)
        netkit.validate_recipe(dict(base, seta='off', mixed_platform=True))
        self.assertEqual(netkit.session_seta(base), 'all')
        self.assertEqual(netkit.session_seta(dict(base, mixed_platform=True)), 'off')
        args = netkit.overlay_arguments(dict(base, seta='majority'), 'save', 'dll', 'out')
        self.assertEqual(args[args.index('--seta') + 1], 'majority')
        self.assertNotIn('--seta', netkit.overlay_arguments(base, 'save', 'dll', 'out'))

    def test_a_hosted_session_is_built_again_for_another_rule(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            overlay, save = folder / 'overlay', folder / 'session-save.xml.gz'
            overlay.mkdir()
            save.write_bytes(b'save')
            recipe = fakes.recipe_for(2, 'a' * 64, 'b' * 64)
            (overlay / netkit.RECIPE).write_text(json.dumps(recipe))
            files = netkit.session_of_overlay(overlay, save)
            kit = mock.Mock(gate_dll=folder / 'gate.dll')
            runs = []

            def run(command, **kw):
                runs.append(command)
                out = Path(command[command.index('--out') + 1])
                out.mkdir()
                (out / netkit.RECIPE).write_text(json.dumps(dict(recipe, seta=command[command.index('--seta') + 1])))
                return mock.Mock(returncode=0, stdout='', stderr='')
            self.assertIs(netkit.session_with_seta(kit, files, '', run=run), files)       # the session's own
            self.assertIs(netkit.session_with_seta(kit, files, 'all', run=run), files)    # what it has
            self.assertFalse(runs)
            again = netkit.session_with_seta(kit, files, 'majority', log=lambda *a: None, run=run)
            self.assertEqual(len(runs), 1)
            self.assertEqual(again.recipe['seta'], 'majority')
            self.assertEqual(again.overlay, overlay)
            self.assertEqual(json.loads((overlay / netkit.RECIPE).read_text())['seta'], 'majority')
            self.assertFalse((folder / 'overlay.seta').exists() or (folder / 'overlay.old').exists())
            with self.assertRaisesRegex(netkit.KitError, 'no such rule'):
                netkit.session_with_seta(kit, files, 'fast', run=run)


if __name__ == '__main__':
    unittest.main()
