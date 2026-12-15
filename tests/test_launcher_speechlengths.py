"""The table of spoken line lengths (speechlengths.py, native_gate_speech_language): made from the game's English text only, so
a German and an English PC with the same game write the same bytes; an extension's line replaces the base's; a non-stock
extension is not read; the profile gets the file. Synthetic catalogs only (no game text)."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import profile, session, speechlengths  # noqa: E402
from test_launcher_newsession import pack  # noqa: E402

EN = ('<?xml version="1.0" encoding="utf-8"?><language id="44">'
      '<page id="20102"><t id="1131">Target(the readout) acquired.</t><t id="1132">{20102,1131} Again.</t></page>'
      '<page id="10002"><t id="555">Docking granted.</t></page></language>')
DE = ('<?xml version="1.0" encoding="utf-8"?><language id="49">'
      '<page id="20102"><t id="1131">Ziel erfasst und markiert.</t><t id="1132">{20102,1131} Noch einmal.</t></page>'
      '<page id="10002"><t id="555">Andocken genehmigt, Pilot.</t></page></language>')
DLC_EN = ('<?xml version="1.0" encoding="utf-8"?><language id="44">'
          '<page id="10002"><t id="555">Docking granted, pilot.</t></page><page id="30001"><t id="1">Hello ä there.</t></page></language>')
MOD_EN = ('<?xml version="1.0" encoding="utf-8"?><language id="44"><page id="30001"><t id="1">A mod line much longer than the DLC.</t>'
          '</page></language>')


def game_with(root, second_language):
    root = Path(root)
    pack(root / '01.cat', [('t/0001-l044.xml', EN), ('t/0001-l049.xml', DE if second_language else EN)])
    pack(root / 'extensions/ego_dlc_split/ext_01.cat', [('t/0001-l044.xml', DLC_EN)])
    pack(root / 'extensions/not_stock/ext_01.cat', [('t/0001-l044.xml', MOD_EN)])
    return root


def rows(data):
    count, zero = struct.unpack_from('<II', data, 8)
    return data[:8], zero, [struct.unpack_from('<III', data, 16 + 12 * i) for i in range(count)]


class SpeechLengthTests(unittest.TestCase):
    def test_the_table_is_the_english_text_counted_as_x4_shows_it(self):
        with tempfile.TemporaryDirectory() as d:
            game = game_with(Path(d) / 'game', True)
            magic, zero, table = rows(speechlengths.build(game, Path(d) / 'cache'))
            self.assertEqual((magic, zero), (speechlengths.MAGIC, 0))
            self.assertEqual(table, sorted(table))
            got = {(p, l): n for p, l, n in table}
            self.assertEqual(got[(20102, 1131)], len('Target acquired.'))          # the writers' note left out
            self.assertEqual(got[(20102, 1132)], len('Target acquired. Again.'))   # a reference resolved
            self.assertEqual(got[(10002, 555)], len('Docking granted, pilot.'))    # the DLC's line replaces the base's
            self.assertEqual(got[(30001, 1)], len('Hello ä there.'))           # code points, not bytes; no mod line

    def test_two_pcs_in_two_languages_write_the_same_bytes(self):
        with tempfile.TemporaryDirectory() as d:
            german = speechlengths.build(game_with(Path(d) / 'a', True), Path(d) / 'ca')
            english = speechlengths.build(game_with(Path(d) / 'b', False), Path(d) / 'cb')
            self.assertEqual(german, english)

    def test_the_profile_gets_the_file_and_a_game_without_text_gets_an_empty_table(self):
        with tempfile.TemporaryDirectory() as d:
            game = game_with(Path(d) / 'game', True)
            path = profile.prepare(45850, ['x4_lan_lab'], root=Path(d) / 'profiles', game=game)
            data = (path / speechlengths.SPEECH_FILE).read_bytes()
            self.assertEqual(profile.speech_lines, 4)
            self.assertEqual(len(data), 16 + 12 * 4)
            empty = Path(d) / 'empty'
            empty.mkdir()
            self.assertEqual(speechlengths.write(Path(d) / 'profiles', empty, Path(d) / 'c2'), 0)
            self.assertEqual(rows((Path(d) / 'profiles' / speechlengths.SPEECH_FILE).read_bytes())[2], [])
            path = profile.prepare(45851, ['x4_lan_lab'], root=Path(d) / 'profiles')   # no game named: no file
            self.assertFalse((path / speechlengths.SPEECH_FILE).exists())

    def test_the_cache_is_used_while_the_catalogs_are_unchanged(self):
        with tempfile.TemporaryDirectory() as d:
            game = game_with(Path(d) / 'game', True)
            cache = Path(d) / 'cache'
            first = speechlengths.build(game, cache)
            cached = list(cache.glob('speech-lengths-*.bin'))
            self.assertEqual(len(cached), 1)
            cached[0].write_bytes(first + b'')
            self.assertEqual(speechlengths.build(game, cache), first)
            pack(game / 'extensions/ego_dlc_split/ext_01.cat', [('t/0001-l044.xml', DLC_EN.replace('pilot', 'captain'))])
            self.assertNotEqual(speechlengths.build(game, cache), first)


class ClientLanguageTests(unittest.TestCase):
    def test_a_test_client_runs_another_language(self):
        self.assertEqual(session.client_language('2:49', 2), 49)
        self.assertIsNone(session.client_language('2:49', 1))
        self.assertIsNone(session.client_language('', 1))
        self.assertIsNone(session.client_language(None, 1))
        self.assertEqual(session.client_language('1:44, 2:7', 2), 7)
        with self.assertRaises(SystemExit):
            session.client_language('two:49', 2)
        from unittest import mock
        with mock.patch.dict('os.environ', {'X4LS_CLIENT_LANGUAGE': '2:49'}):
            command = session.client_command(Path('example-game'), 45851, 2)
            self.assertEqual(command[command.index('-language') + 1], '49')
            self.assertNotIn('-language', session.client_command(Path('example-game'), 45850, 1))


if __name__ == '__main__':
    unittest.main()
