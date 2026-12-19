"""The keys that open a player's chat (chatkeys.py, 13 Dec): the player's own choice (--chat-key, the page's, a /chatkey
kept in the profile), the default '/', '\\' and F11, and the automatic switch when the player's own X4 controls bind a chat key,
down to the chat's start line. Synthetic input maps and profile folders only (made-up bindings); no player's profile is
read and no X4 runs: this proves the launcher's choice and the chat's words, not X4's keyboard."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))

from lockstep.launcher import chatkeys, lobby  # noqa: E402


def inputmap(*bindings, removed=()):
    """An inputmap.xml in X4's format with keyboard bindings (action id, keycode name) and removed ones."""
    rows = [f'  <action id="{a}" source="INPUT_SOURCE_KEYBOARD" code="INPUT_KEYCODE_{c}" />' for a, c in bindings]
    rows += [f'  <action id="{a}" source="INPUT_SOURCE_KEYBOARD" code="INPUT_KEYCODE_{c}" removed="true" />'
             for a, c in removed]
    rows.append('  <state id="INPUT_STATE_STRAFE_LEFT" source="INPUT_SOURCE_KEYBOARD" code="INPUT_KEYCODE_A" />')
    rows.append('  <action id="INPUT_ACTION_FIRE" source="INPUT_SOURCE_MOUSE_BUTTON" code="1" />')
    return ('<?xml version="1.0" encoding="UTF-8"?>\n<inputmap version="196" id="1" name="custom">\n'
            + '\n'.join(rows) + '\n</inputmap>\n')


class ChatKeys(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: shutil.rmtree(self.dir, ignore_errors=True))
        self.profile = self.dir / 'profile'
        self.profile.mkdir()
        self.player = self.dir / 'player.json'

    def controls(self, *bindings, **kw):
        (self.profile / 'inputmap.xml').write_text(inputmap(*bindings, **kw), encoding='utf-8')

    def resolve(self, given=''):
        return chatkeys.resolve(given, self.profile, self.player)

    def test_default_keys_and_no_lines_without_a_binding(self):
        self.assertEqual(self.resolve(), (('slash', 'backslash', 'f11'), 'default', []))
        self.controls(('INPUT_ACTION_TOGGLE_MAP', 'M'), ('INPUT_ACTION_X', 'SLASH_CONTROL'), ('INPUT_ACTION_Y', 'SLASH_ALT'))
        self.assertEqual(self.resolve(), (('slash', 'backslash', 'f11'), 'default', []))   # Ctrl or Alt: the chat ignores those
        self.assertEqual(chatkeys.session_lines('', self.profile, self.player), '')

    def test_a_bound_slash_leaves_the_other_key_and_says_so(self):
        self.controls(('INPUT_ACTION_TOGGLE_SCAN_MODE', 'SLASH'))
        keys, source, switched = self.resolve()
        self.assertEqual((keys, source), (('backslash', 'f11'), 'default'))
        self.assertEqual(switched, [{'key': 'slash', 'action': 'INPUT_ACTION_TOGGLE_SCAN_MODE'}])
        logs = []
        text = chatkeys.session_lines('', self.profile, self.player, log=logs.append)
        self.assertEqual(text, "X4LAN_CONFIG.native_gate_chat_keys = {'backslash', 'f11'}\n"
                               "X4LAN_CONFIG.native_gate_chat_switched = {{key = 'slash', action = 'INPUT_ACTION_TOGGLE_SCAN_MODE'}}\n")
        self.assertEqual(logs, ['lobby: chat keys backslash f11 (slash is bound to INPUT_ACTION_TOGGLE_SCAN_MODE; default)'])
        # with Shift it counts too (the chat opens on a press with Shift held); a removed binding does not
        self.controls(('INPUT_ACTION_A', 'SLASH_SHIFT'))
        self.assertEqual(self.resolve()[0], ('backslash', 'f11'))
        self.controls(removed=[('INPUT_ACTION_A', 'SLASH')])
        self.assertEqual(self.resolve()[0], ('slash', 'backslash', 'f11'))

    def test_both_bound_takes_the_first_free_key_of_the_order(self):
        self.controls(('INPUT_ACTION_A', 'SLASH'), ('INPUT_ACTION_B', 'BACKSLASH'), ('INPUT_ACTION_C', 'RBRACKET'))
        self.assertEqual(self.resolve()[0], ('f11',))                       # F11 is left
        self.controls(('INPUT_ACTION_A', 'SLASH'), ('INPUT_ACTION_B', 'BACKSLASH'), ('INPUT_ACTION_C', 'RBRACKET'),
                      ('INPUT_ACTION_D', 'F11'))
        keys, _source, switched = self.resolve()
        self.assertEqual(keys, ('lbracket',))
        self.assertEqual([s['key'] for s in switched], ['slash', 'backslash', 'f11'])
        self.controls(*[(f'INPUT_ACTION_{k}', k.upper()) for k in (*chatkeys.KEY_ORDER, 'f11')])
        self.assertEqual(self.resolve(), (('slash', 'backslash', 'f11'), 'default', []))   # nothing free: as they were

    def test_x4s_debug_binding_of_f11_is_not_a_binding(self):
        # every X4 9.00 default map binds F11 to INPUT_ACTION_DEBUG_F11 (nothing in a released game): F11 stays
        self.controls(('INPUT_ACTION_DEBUG_F11', 'F11'), ('INPUT_ACTION_DEBUG_F10', 'F10'))
        self.assertEqual(self.resolve(), (('slash', 'backslash', 'f11'), 'default', []))
        self.assertNotIn('F11', chatkeys.bound_keys(self.profile))

    def test_the_players_own_choice_and_its_precedence(self):
        self.assertEqual(self.resolve('F7')[:2], (('f7',), 'given'))
        self.assertEqual(chatkeys.set_page_keys('] \\', self.player), ('rbracket', 'backslash'))
        self.assertEqual(json.loads(self.player.read_text(encoding='utf-8'))['chat_keys'], 'rbracket backslash')
        self.assertEqual(self.resolve()[:2], (('rbracket', 'backslash'), 'page'))
        self.assertEqual(self.resolve('/,f8')[:2], (('slash', 'f8'), 'given'))
        chatkeys.set_page_keys('', self.player)
        self.assertNotIn('chat_keys', json.loads(self.player.read_text(encoding='utf-8')))
        # a /chatkey kept by X4 in the multiplayer profile's uidata.xml (X4LAN_CHAT_SAVED)
        (self.profile / 'uidata.xml').write_text(
            '<uidata>\n<savedvariable>X4LAN_CHAT_SAVED = {["name"]="Ana",["keys"]="rbracket f8"}</savedvariable>\n</uidata>\n',
            encoding='utf-8')
        self.assertEqual(self.resolve()[:2], (('rbracket', 'f8'), 'chat'))
        self.assertEqual(chatkeys.session_lines('', self.profile, self.player),
                         "X4LAN_CONFIG.native_gate_chat_keys = {'rbracket', 'f8'}\n")
        # the chosen key bound by the player's controls: switched as well
        self.controls(('INPUT_ACTION_NEXT_TARGET', 'RBRACKET'))
        keys, source, switched = self.resolve()
        self.assertEqual((keys, source, [s['key'] for s in switched]), (('f8',), 'chat', ['rbracket']))

    def test_key_spelling(self):
        self.assertEqual(chatkeys.parse_keys('/ \\ ] INPUT_KEYCODE_SEMICOLON F12 g g nonsense Return ä'),
                         ('slash', 'backslash', 'rbracket', 'semicolon', 'f12', 'G'))
        self.assertEqual(chatkeys.parse_keys(''), ())

    def test_session_config_carries_the_lines(self):
        overlay = self.dir / 'ov'
        (overlay / 'ui').mkdir(parents=True)
        (overlay / 'ui' / 'config.lua.append').write_text('', encoding='utf-8')
        self.controls(('INPUT_ACTION_TOGGLE_MAP', 'SLASH'))
        lines = chatkeys.session_lines('', self.profile, self.player)
        text = lobby.session_config(overlay, [], 2, 47000, 'cd' * 16, 2, 45850, 1800000000, '127.0.0.1', adaptive=False,
                                    chat_keys=lines)
        self.assertIn("X4LAN_CONFIG.native_gate_chat_keys = {'backslash', 'f11'}\n", text)
        self.assertIn('native_gate_chat_switched', text)
        self.assertNotIn('native_gate_chat_keys',
                         lobby.session_config(overlay, [], 2, 47000, 'cd' * 16, 2, 45850, 1800000000, '127.0.0.1',
                                              adaptive=False))

    def test_the_chat_says_the_switch_once_and_names_the_key(self):
        """The config lines through the chat itself (lupa, native_gate_chat.lua): the start notice and the hint."""
        import test_native_gate_chat as chat
        self.controls(('INPUT_ACTION_TOGGLE_MAP', 'SLASH'))
        x = chat.FakeX4(self, cfg={'native_gate_tick_hz': 30})
        x.run('X4LAN_CONFIG={}\n' + chatkeys.session_lines('', self.profile, self.player)
              + 'cfg.native_gate_chat_keys=X4LAN_CONFIG.native_gate_chat_keys\n'
                'cfg.native_gate_chat_switched=X4LAN_CONFIG.native_gate_chat_switched\n'
                'X4LAN_CHAT.started=false section=X4LAN_CHAT.start{cfg=cfg,gate=gate,slot=2,clients=3}')
        self.assertEqual(chat.items(x.M.chat_keys), [0xdc, 0x7a])
        x.apply(1, ['', '', ''])
        x.update(3)
        self.assertEqual(chat.chat_texts(x), ['Your controls use / for toggle map: the chat opens with \\ or F11 for you.',
                                              'Press \\ or F11 to chat with the other players.'])


class PageRow(unittest.TestCase):
    """The Multiplayer page's "Chat key" row: CHATKEY|<text> kept for the install, shown back with where it came from."""

    def test_the_request_and_the_flow(self):
        import os
        from unittest import mock
        import netplay_fakes as fakes
        from lockstep.launcher import netkit, netplay
        request = netplay.parse_request('CHATKEY|] F7')
        self.assertEqual((request.kind, request.text), ('CHATKEY', '] F7'))
        self.assertEqual(netplay.request_text(request), 'CHATKEY|] F7')
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / 'player.json'
            profile = Path(d) / 'profile'
            profile.mkdir()
            (profile / 'inputmap.xml').write_text(inputmap(('INPUT_ACTION_TOGGLE_MAP', 'RBRACKET')), encoding='utf-8')

            class Backend(fakes.FakeBackend):
                def chat_keys_view(self):
                    return chatkeys.page_view('', profile, path)

            kit = netkit.Kit(fakes.release_kit(Path(d) / 'kit', release='0123456789ab-ba9876543210'))
            config = netplay.FlowConfig(kit=kit, release=kit.release, master_url='http://master.example.org:47100',
                                        port=47000, load_wait=20)
            with mock.patch.dict(os.environ, {'X4LS_PLAYER_FILE': str(path), 'X4LS_STEAM_NAME': ''}):
                flow = netplay.Flow(config, Backend(Path(d) / 'work'), net=fakes.network(fakes.FakeMaster()),
                                    log=lambda *_: None)
                try:
                    self.assertEqual(flow.state.view()[3]['chat_keys'],
                                     {'keys': 'slash backslash f11', 'source': 'default', 'from': 'the default'})
                    flow.request('CHATKEY|] F7')
                    self.assertEqual(flow.state.view()[3]['chat_keys'],
                                     {'keys': 'f7', 'source': 'page', 'from': 'your own; your controls use rbracket'})
                    flow.request('CHATKEY|')
                    self.assertEqual(flow.state.view()[3]['chat_keys']['source'], 'default')
                finally:
                    flow.cancel()


if __name__ == '__main__':
    unittest.main()
