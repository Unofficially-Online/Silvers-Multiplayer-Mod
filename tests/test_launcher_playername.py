"""A player's name (names-1, 10 Dec): the page's own name, else the Steam display name read from Steam's local
loginusers.vdf; clean-up, the same name twice in one game, and the precedence. Synthetic Steam folders only (made-up
names and account numbers); this PC's Steam is never read."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))

from lockstep.launcher import playername  # noqa: E402

BASE = playername.STEAM_ID_BASE


def login_users(*blocks):
    """loginusers.vdf's text for (account number, persona name, extra fields) blocks, as Steam writes it."""
    lines = ['"users"', '{']
    for account, persona, extra in blocks:
        lines += [f'\t"{BASE + account}"', '\t{', f'\t\t"AccountName"\t\t"login{account}"', f'\t\t"PersonaName"\t\t"{persona}"']
        lines += [f'\t\t"{k}"\t\t"{v}"' for k, v in extra.items()]
        lines.append('\t}')
    lines.append('}')
    return '\n'.join(lines) + '\n'


class Steam(unittest.TestCase):
    def folder(self, text):
        root = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: __import__('shutil').rmtree(root, ignore_errors=True))
        (root / 'config').mkdir()
        (root / 'config' / 'loginusers.vdf').write_text(text, encoding='utf-8')
        return root

    def test_the_logged_on_accounts_persona_name(self):
        root = self.folder(login_users((11, 'PlayerOne', {'timestamp': '100'}), (22, 'PlayerTwo', {'timestamp': '900'})))
        self.assertEqual(playername.steam_persona_name(root, account='11'), 'PlayerOne')
        self.assertEqual(playername.steam_persona_name(root, account='22'), 'PlayerTwo')

    def test_nobody_logged_on_most_recent_then_newest(self):
        root = self.folder(login_users((11, 'PlayerOne', {'MostRecent': '1', 'Timestamp': '100'}),
                                       (22, 'PlayerTwo', {'MostRecent': '0', 'Timestamp': '900'})))
        self.assertEqual(playername.steam_persona_name(root, account=''), 'PlayerOne')
        root = self.folder(login_users((11, 'PlayerOne', {'timestamp': '100'}), (22, 'PlayerTwo', {'timestamp': '900'})))
        self.assertEqual(playername.steam_persona_name(root, account=''), 'PlayerTwo')
        self.assertEqual(playername.steam_persona_name(root, account='33'), 'PlayerTwo')   # not in the file

    def test_no_steam_no_file_or_an_unreadable_one(self):
        self.assertEqual(playername.steam_persona_name(Path(tempfile.gettempdir()) / 'no-steam-here-names1', account=''), '')
        self.assertEqual(playername.steam_persona_name(self.folder('"users"\n{\n\t"1"\n'), account=''), '')
        self.assertEqual(playername.steam_persona_name(self.folder('"other"\n{\n}\n'), account=''), '')
        with mock.patch.object(playername, 'steam_root', return_value=None):
            self.assertEqual(playername.steam_persona_name(account=''), '')

    def test_only_the_display_name_is_taken_and_cleaned(self):
        root = self.folder(login_users((11, 'Player{One}|\\x', {})))
        self.assertEqual(playername.steam_persona_name(root, account='11'), 'PlayerOnex')


class Names(unittest.TestCase):
    def test_clean(self):
        self.assertEqual(playername.clean('  Player\tOne \n'), 'Player One')
        self.assertEqual(playername.clean('a\x1b[31mb‮c'), 'a[31mbc')          # control and bidi characters
        self.assertEqual(playername.clean('{1001,1}|"\\'), '1001,1')
        self.assertEqual(len(playername.clean('x' * 40)), playername.NAME_CHARS)
        self.assertLessEqual(len(playername.clean('é' * 30).encode('utf-8')), playername.NAME_BYTES)
        self.assertEqual(playername.clean(None), '')

    def test_the_same_name_twice_in_one_game(self):
        self.assertEqual(playername.distinct({1: 'Ana', 2: 'ana', 3: 'Ben', 4: 'Ana'}),
                         {1: 'Ana', 2: 'ana (2)', 3: 'Ben', 4: 'Ana (3)'})
        self.assertEqual(playername.without_suffix('ana (2)'), 'ana')
        self.assertEqual(playername.without_suffix('Agent (007)'), 'Agent (007)')


class Precedence(unittest.TestCase):
    def setUp(self):
        self.path = Path(tempfile.mkdtemp()) / 'player.json'
        self.addCleanup(lambda: __import__('shutil').rmtree(self.path.parent, ignore_errors=True))
        patcher = mock.patch.dict(os.environ, {'X4LS_STEAM_NAME': ''})
        patcher.start()
        self.addCleanup(patcher.stop)

    def resolve(self, **kw):
        return playername.resolve(path=self.path, steam=lambda: 'PlayerSteam', **kw)

    def test_given_page_chat_steam_none(self):
        self.assertEqual(self.resolve(), ('PlayerSteam', 'steam'))
        self.assertEqual(self.resolve(profile_name='PlayerChat'), ('PlayerChat', 'chat'))
        self.assertEqual(playername.set_page_name(' Player\nPage ', self.path), 'Player Page')
        self.assertEqual(self.resolve(profile_name='PlayerChat'), ('Player Page', 'page'))
        self.assertEqual(self.resolve(given='PlayerGiven', profile_name='PlayerChat'), ('PlayerGiven', 'given'))
        self.assertEqual(playername.set_page_name('', self.path), '')                 # empty: back to Steam's
        self.assertEqual(self.resolve(), ('PlayerSteam', 'steam'))
        self.assertEqual(json.loads(self.path.read_text(encoding='utf-8')), {})
        self.assertEqual(playername.resolve(path=self.path, steam=lambda: ''), ('', 'none'))

    def test_test_lanes_and_the_switch(self):
        self.assertEqual(self.resolve(own_lobby=False), ('', 'none'))                 # x4ls lobby --lane K
        with mock.patch.dict(os.environ, {'X4LS_STEAM_NAME': '1'}):
            self.assertEqual(self.resolve(own_lobby=False), ('PlayerSteam', 'steam'))
        with mock.patch.dict(os.environ, {'X4LS_STEAM_NAME': '0'}):
            self.assertEqual(self.resolve(), ('', 'none'))

    def test_a_broken_file_is_no_name(self):
        self.path.write_text('{not json', encoding='utf-8')
        self.assertEqual(playername.page_name(self.path), '')
        self.assertEqual(playername.set_page_name('PlayerOne', self.path), 'PlayerOne')
        self.assertEqual(playername.page_name(self.path), 'PlayerOne')

    def test_the_page_view(self):
        self.assertEqual(playername.page_view('PlayerOne', 'steam'), {'name': 'PlayerOne', 'source': 'steam', 'from': 'from Steam'})
        self.assertEqual(playername.page_view('', 'none')['from'], 'no name: the others see Player and your number')


if __name__ == '__main__':
    unittest.main()
