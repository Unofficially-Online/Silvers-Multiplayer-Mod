"""Where X4 Online finds X4 (launcher game.locate): Steam's libraries first, then the folder the player chose in the
status window ("Choose the X4 folder"), kept in the launcher's settings file. Synthetic folders only: no Steam, no X4."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import game  # noqa: E402


class GameFolderTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.local = self.root / 'kit' / 'repo' / '.local'
        self.nosteam = self.root / 'nosteam'   # no libraryfolders.vdf: as a PC without Steam

    def tearDown(self):
        self.tmp.cleanup()

    def steam_with_x4(self):
        steam = self.root / 'Steam'
        (steam / 'steamapps').mkdir(parents=True)
        (steam / 'steamapps' / 'libraryfolders.vdf').write_text('"libraryfolders"\n{\n "0"\n {\n  "path" "%s"\n }\n}\n'
                                                                % str(steam).replace('\\', '\\\\'))
        (steam / 'steamapps' / f'appmanifest_{game.APP_ID}.acf').write_text('"AppState" {}')
        x4 = steam / 'steamapps' / 'common' / 'X4 Foundations'
        x4.mkdir(parents=True)
        (x4 / 'X4.exe').write_bytes(b'MZ')
        return steam, x4

    def x4_folder(self, name='Copy of X4'):
        folder = self.root / name
        folder.mkdir(parents=True)
        (folder / 'X4.exe').write_bytes(b'MZ')
        return folder

    def test_steam_first_then_the_chosen_folder(self):
        chosen = self.x4_folder()
        game.write_settings({'game': str(chosen)}, self.local)
        steam, x4 = self.steam_with_x4()
        self.assertEqual(game.locate(steam=steam, local=self.local), (x4, 'steam'))
        self.assertEqual(game.locate(steam=self.nosteam, local=self.local), (chosen, 'chosen'))
        self.assertEqual(game.find_install(steam=self.nosteam, local=self.local), chosen)

    def test_nothing_found_in_plain_words(self):
        with self.assertRaises(game.NotFound) as caught:
            game.locate(steam=self.nosteam, local=self.local)
        self.assertEqual(caught.exception.kind, 'none')
        self.assertIsInstance(caught.exception, SystemExit)   # every caller that stopped on a missing X4 still does
        self.assertIn('could not find X4: Foundations on this PC', str(caught.exception))
        self.assertNotIn('--game', str(caught.exception))

    def test_a_chosen_folder_that_went_is_said(self):
        chosen = self.x4_folder()
        game.write_settings({'game': str(chosen), 'other': 1}, self.local)
        (chosen / 'X4.exe').unlink()
        with self.assertRaises(game.NotFound) as caught:
            game.locate(steam=self.nosteam, local=self.local)
        self.assertEqual((caught.exception.kind, caught.exception.folder), ('gone', chosen))

    def test_a_broken_settings_file_is_no_choice(self):
        self.local.mkdir(parents=True)
        game.settings_path(self.local).write_text('{not json')
        self.assertIsNone(game.chosen_folder(self.local))
        game.settings_path(self.local).write_text('[1]')
        self.assertIsNone(game.chosen_folder(self.local))

    def test_a_folder_is_checked_for_x4_and_its_build(self):
        empty = self.root / 'Empty'
        empty.mkdir()
        folder, why = game.check_folder(empty)
        self.assertIsNone(folder)
        self.assertIn('There is no X4.exe in', why)
        x4 = self.x4_folder('Library/steamapps/common/X4 Foundations')
        folder, why = game.check_folder(x4)   # an X4.exe of no build X4 Online plays (2 bytes)
        self.assertIsNone(folder)
        self.assertIn('is a version X4 Online does not support', why)
        self.assertIn('X4 build 611726', why)
        with mock.patch.object(game, 'exe_build', return_value=game.BUILDS[-1]):
            for picked in (x4, self.root / 'Library', self.root / 'Library' / 'steamapps', x4.parent):
                self.assertEqual(game.check_folder(picked), (x4, None), picked)

    def test_the_choice_from_the_window_is_kept_or_refused(self):
        choice = self.local / 'x4ls' / game.CHOICE_NAME
        self.assertEqual(game.take_choice(self.local), (None, None))   # none written
        choice.parent.mkdir(parents=True)
        choice.write_text(json.dumps({'folder': str(self.root / 'nowhere')}))
        folder, why = game.take_choice(self.local)
        self.assertIsNone(folder)
        self.assertIn('There is no X4.exe', why)
        self.assertFalse(choice.exists())                  # a refused choice is asked for again
        self.assertIsNone(game.chosen_folder(self.local))
        x4 = self.x4_folder()
        choice.write_text(json.dumps({'folder': str(x4)}))
        with mock.patch.object(game, 'exe_build', return_value=game.BUILDS[0]):
            self.assertEqual(game.take_choice(self.local), (x4, None))
        self.assertEqual(game.chosen_folder(self.local), x4)
        self.assertFalse(choice.exists())

    def test_the_supported_builds_in_words(self):
        text = game.supported_text()
        self.assertTrue(text.startswith('X4 Online works with X4: Foundations 9.00 (X4 build 611726, Steam build 23660954)'))
        for b in game.BUILDS:
            self.assertIn(f"X4 build {b['number']}", text)
        self.assertNotIn('environment_zone', text)   # the build table's internal name is no word for a player
        self.assertNotIn('gate', text)


if __name__ == '__main__':
    unittest.main()
