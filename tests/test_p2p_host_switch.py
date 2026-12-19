"""Direct connections between players as the host's choice (the Host form's switch): HOST's p2p=on|off field, the
session's recipe settings every joiner builds from (netkit.session_with_p2p), the host's own relay and the master's relay
following them (session.overlay_p2p, relays.recipe_settings). Synthetic files and fakes only: no X4, no relay runs."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import netkit, netplay, session  # noqa: E402
from lockstep.master import relays  # noqa: E402
import netplay_fakes as fakes  # noqa: E402
from master_support import recipe as master_recipe  # noqa: E402


class HostRequest(unittest.TestCase):
    def test_the_field_in_any_order_and_back(self):
        for text in ('HOST|1|3|Game|company=own|p2p=on', 'HOST|1|3|Game|p2p=on|company=own',
                     'HOST|1|3|Game|seta=majority|p2p=on|relations=hostile|company=own'):
            r = netplay.parse_request(text)
            self.assertEqual((r.mode, r.p2p, r.name), ('factions', 'on', 'Game'), text)
        self.assertEqual(netplay.parse_request('HOST|0|2|Game|x4ep1_gamestart_terran1|p2p=off').p2p, 'off')
        self.assertEqual(netplay.parse_request('HOST|0|2|Game').p2p, '')                  # an older page: the default
        self.assertEqual(netplay.parse_request('HOST|0|2|Game|p2p=yes').name, 'Gamep2p=yes')   # not a choice: the name's text
        r = netplay.Request('HOST', players=2, name='G', mode='coop', p2p='on')
        self.assertEqual(netplay.request_text(r), 'HOST|0|2|G|company=shared|p2p=on')
        self.assertEqual(netplay.parse_request(netplay.request_text(r)).p2p, 'on')
        self.assertIn(' p2p=on ', netplay.describe(r))
        self.assertNotIn('p2p', netplay.describe(netplay.Request('HOST', players=2, name='G')))
        self.assertEqual(netkit.P2P_DEFAULT, 'off')   # the page's own default (native_gate_lobby.lua lobby.P2P_DEFAULT)
        page = (ROOT / 'tools/dev/native_gate_lobby.lua').read_text(encoding='utf-8')
        self.assertIn(f"lobby.P2P_DEFAULT = '{netkit.P2P_DEFAULT}'", page)


class SessionSetting(unittest.TestCase):
    def test_the_recipe_carries_it_and_a_hosted_session_is_built_again(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            overlay, save = folder / 'overlay', folder / 'session-save.xml.gz'
            overlay.mkdir()
            save.write_bytes(b'save')
            recipe = fakes.recipe_for(2, 'a' * 64, 'b' * 64)
            recipe['set'] = list(recipe.get('set') or []) + ['native_gate_tick_hz=30']
            (overlay / netkit.RECIPE).write_text(json.dumps(recipe))
            files = netkit.session_of_overlay(overlay, save)
            kit = mock.Mock(gate_dll=folder / 'gate.dll')
            runs = []

            def run(command, **kw):
                runs.append(command)
                out = Path(command[command.index('--out') + 1])
                out.mkdir()
                sets = [command[i + 1] for i, part in enumerate(command) if part == '--set']
                (out / netkit.RECIPE).write_text(json.dumps(dict(recipe, set=sets)))
                return mock.Mock(returncode=0, stdout='', stderr='')
            self.assertFalse(netkit.recipe_p2p(files.recipe))
            for choice in ('', None, 'off', 'maybe'):   # the session's own, what it has, not a choice: unchanged
                self.assertIs(netkit.session_with_p2p(kit, files, choice, run=run), files)
            self.assertFalse(runs)
            on = netkit.session_with_p2p(kit, files, 'on', log=lambda *a: None, run=run)
            self.assertEqual(len(runs), 1)
            self.assertIn('native_gate_p2p=true', on.recipe['set'])
            self.assertIn('native_gate_tick_hz=30', on.recipe['set'])           # the other settings stay
            self.assertTrue(netkit.recipe_p2p(on.recipe))
            self.assertEqual(on.overlay, overlay)
            netkit.validate_recipe(on.recipe)                                    # a joiner takes it
            args = netkit.overlay_arguments(on.recipe, 'save', 'dll', 'out')
            self.assertIn('native_gate_p2p=true', [args[i + 1] for i, part in enumerate(args) if part == '--set'])
            self.assertIs(netkit.session_with_p2p(kit, on, 'on', run=run), on)
            off = netkit.session_with_p2p(kit, on, 'off', log=lambda *a: None, run=run)   # a kept session turned off
            self.assertEqual(len(runs), 2)
            self.assertFalse(netkit.recipe_p2p(off.recipe))
            self.assertEqual([s for s in off.recipe['set'] if 'p2p' in s], [])

    def test_the_last_line_counts(self):
        self.assertTrue(netkit.recipe_p2p({'set': ['native_gate_p2p=false', 'native_gate_p2p = true']}))
        self.assertFalse(netkit.recipe_p2p({'set': ['native_gate_p2p=true', 'native_gate_p2p=false']}))
        self.assertFalse(netkit.recipe_p2p({}))


class Relays(unittest.TestCase):
    def test_the_hosts_own_relay_follows_the_sessions_setting(self):
        env = {'X4LS_P2P': '0'}
        with tempfile.TemporaryDirectory() as d:
            overlay = Path(d)
            (overlay / 'ui').mkdir()
            config = overlay / 'ui/config.lua.append'
            config.write_text('X4LAN_CONFIG.enabled = true\n')
            self.assertFalse(session.overlay_p2p(overlay))
            self.assertEqual(session.p2p_relay_args(env, overlay), [])
            config.write_text('X4LAN_CONFIG.enabled = true\nX4LAN_CONFIG.native_gate_p2p = true\n')
            self.assertTrue(session.overlay_p2p(overlay))
            self.assertEqual(session.p2p_relay_args(env, overlay), ['--adaptive-p2p'])
            self.assertEqual(session.p2p_relay_args(dict(env, X4LS_ADAPTIVE_FORWARD='0'), overlay), [])   # needs forwarding
            config.write_text('X4LAN_CONFIG.native_gate_p2p = true\nX4LAN_CONFIG.native_gate_p2p = false\n')
            self.assertFalse(session.overlay_p2p(overlay))
        self.assertFalse(session.overlay_p2p(Path('play-recipe.json')))   # the master's relay: no overlay folder
        self.assertEqual(session.p2p_relay_args({'X4LS_P2P': '1'}), ['--adaptive-p2p'])   # this PC's switch, as before

    def test_the_masters_relay_follows_the_recipe(self):
        with mock.patch.dict(os.environ, {'X4LS_P2P': '0', 'X4LS_ADAPTIVE_FORWARD': '1'}):
            plain = relays.recipe_settings(master_recipe(), 2, (), adaptive=True)
            on = relays.recipe_settings(master_recipe(sets=['native_gate_p2p=true']), 2, (), adaptive=True)
            fixed = relays.recipe_settings(master_recipe(sets=['native_gate_p2p=true']), 2, ())
            self.assertEqual((plain.p2p, on.p2p, fixed.p2p), (False, True, False))
            with tempfile.TemporaryDirectory() as folder:
                run = Path(folder)

                def command(settings):
                    return relays.relay_command(settings, 47210, 'a' * 32, run, '0.0.0.0', ['203.0.113.10'], run / 'allow.txt')
                self.assertNotIn('--adaptive-p2p', command(plain))
                self.assertEqual(command(on).count('--adaptive-p2p'), 1)
                self.assertNotIn('--adaptive-p2p', command(fixed))


if __name__ == '__main__':
    unittest.main()
