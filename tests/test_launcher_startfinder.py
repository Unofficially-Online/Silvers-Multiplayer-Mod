"""Game starts DISCOVERED from the game's own data as the session's extensions make it (the owner, 15 Dec 2026: the
mod reads the starts of mods by itself, also of mods nobody tested): the game data reader (gamedata: catalogs AND loose
files, subst catalogs, every extension's language file merged, the mods in X4's load order) and the start catalog's
handling of a mod (native_gate_gamestarts.Catalog: a mod's failed diff operation is skipped as X4 skips it; a start
this reader cannot read is listed with the reason) give the Host form's table (hoststarts.load): every start of the
game, the ones not hostable yet greyed with the reason. No line of the product names a mod.

Synthetic game data (packed the way X4 ships it) with stand-in mods; no X4 runs here. RealFilesTests reads a real
installation and real mod folders read-only when X4LS_TEST_REAL_GAME and X4LS_TEST_REAL_MODS (folders, comma separated)
name them; it is skipped otherwise."""
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tools/dev'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from lockstep.launcher import gamedata, hoststarts, mods, netkit, newsession  # noqa: E402
import native_gate_gamestarts as gamestarts  # noqa: E402
from test_launcher_newsession import fake_game, pack  # noqa: E402


def content(ext_id, name, deps=()):
    lines = ''.join(f'<dependency id="{d}" version="100" optional="false"/>' for d in deps)
    return f'<?xml version="1.0" encoding="utf-8"?>\n<content id="{ext_id}" name="{name}" version="100" save="0">{lines}</content>\n'


def start(sid, name, group='1', money='1000', sector='zone001_cluster_90_sector001_macro'):
    return (f'<gamestart id="{sid}" group="{group}" name="{name}">'
            f'<location galaxy="xu_ep2_universe_macro" zone="{sector}"><position x="0" y="0" z="0"/></location>'
            f'<player macro="character_tst_macro" money="{money}"><ship macro="ship_tst_s_fighter_01_a_macro"/></player>'
            '</gamestart>')


def diff(*ops):
    return '<?xml version="1.0" encoding="utf-8"?>\n<diff>' + ''.join(ops) + '</diff>\n'


def add_starts(*starts, group=None):
    grp = f'<add sel="/gamestarts/groups"><group id="{group}" name="Stand-in group"/></add>' if group else ''
    return grp + '<add sel="/gamestarts">' + ''.join(starts) + '</add>'


def language(*pages):
    body = ''.join(f'<page id="{p}">' + ''.join(f'<t id="{i}">{t}</t>' for i, t in lines.items()) + '</page>'
                   for p, lines in pages)
    return f'<?xml version="1.0" encoding="utf-8"?>\n<language id="44">{body}</language>\n'


def loose_mod(folder, ext_id, files, deps=()):
    folder = Path(folder)
    folder.mkdir(parents=True)
    (folder / 'content.xml').write_text(content(ext_id, ext_id, deps), encoding='utf-8')
    for rel, text in files.items():
        path = folder / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')
    return folder


def activate(*folders):
    data = [{'folder': Path(f).name, 'path': str(f), 'id': Path(f).name, 'name': Path(f).name, 'version': '100',
             'sha256': '0' * 64, 'workshop': '', 'link': ''} for f in folders]
    return mock.patch.dict(os.environ, {mods.ENV: json.dumps(data)} if data else {})


class Base(unittest.TestCase):
    def setUp(self):
        patcher = mock.patch.dict(os.environ)
        patcher.start()
        self.addCleanup(patcher.stop)
        for name in [k for k in os.environ if k.startswith(('X4LS_', 'X4MP_', 'X4LAN_'))]:
            os.environ.pop(name, None)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.game = fake_game(self.tmp / 'game')
        # the base game's language file (the stock starts' names are literal in the synthetic data)
        pack(self.game / '03.cat', [('t/0001-l044.xml', language((1021, {1: 'Base text'})))])
        self.cache = self.tmp / 'cache'
        self.mods = self.tmp / 'mods'

    def table(self, *folders):
        with activate(*folders):
            return hoststarts.load(self.game, self.cache, mode='coop', log=lambda text: None)

    def catalog(self, *folders):
        with activate(*folders):
            return newsession.catalog(self.game, self.cache, log=lambda text: None)


class LayeringTests(Base):
    def test_a_loose_mods_starts_are_found_with_its_own_names(self):
        mod = loose_mod(self.mods / 'stand_in_loose', 'ws_1', {
            'libraries/gamestarts.xml': diff(add_starts(start('loose_one', '{77001,1}'), start('loose_two', 'A literal name'),
                                                        group='sg')),
            't/0001-l044.xml': language((77001, {1: 'Text of the mod (a writer\'s note)'}))})
        rows, refused = found = self.table(mod)
        ids = [r['id'] for r in rows] + list(refused)
        self.assertIn('loose_one', ids)
        self.assertIn('loose_two', ids)
        self.assertEqual(found.labels['loose_one'], 'Text of the mod')        # the mod's own text page, merged in
        self.assertEqual(found.labels['loose_two'], 'A literal name')         # a literal name as it is
        self.assertEqual(found.labels['alpha_start'], 'alpha_start')          # the base game's: unchanged
        cat = self.catalog(mod)
        self.assertEqual(cat.origins()['loose_one'], 'stand_in_loose')

    def test_a_packed_mod_and_its_loose_file_over_its_catalog(self):
        mod = self.mods / 'stand_in_packed'
        mod.mkdir(parents=True)
        (mod / 'content.xml').write_text(content('ws_2', 'packed'), encoding='utf-8')
        pack(mod / 'ext_01.cat', [('libraries/gamestarts.xml', diff(add_starts(start('packed_old', 'Old')))),
                                  ('t/0001-l044.xml', language((77002, {1: 'Packed text'})))])
        self.assertIn('packed_old', self.catalog(mod).starts)
        (mod / 'libraries').mkdir()
        (mod / 'libraries' / 'gamestarts.xml').write_text(diff(add_starts(start('packed_new', '{77002,1}'))), encoding='utf-8')
        cat = self.catalog(mod)                                              # a new tree: the loose file is in the key
        self.assertIn('packed_new', cat.starts)
        self.assertNotIn('packed_old', cat.starts)
        self.assertEqual(self.table(mod).labels['packed_new'], 'Packed text')   # the packed language file still read

    def test_mods_load_in_x4s_order_dependencies_first(self):
        # 'a_patch' sorts first by name but depends on 'z_base' (content id ws_z): X4 loads z_base first, so the patch's
        # change to z_base's start applies.
        base = loose_mod(self.mods / 'z_base', 'ws_z', {
            'libraries/gamestarts.xml': diff(add_starts(start('z_start', 'Z', money='10')))})
        patch = loose_mod(self.mods / 'a_patch', 'ws_a', {
            'libraries/gamestarts.xml': diff('<replace sel="/gamestarts/gamestart[@id=\'z_start\']/player/@money">99</replace>')},
            deps=('ws_z',))
        self.assertEqual([n for n, _ in gamedata.x4_order([('a_patch', patch), ('z_base', base)])], ['z_base', 'a_patch'])
        with activate(patch, base):
            self.assertEqual(gamedata.extra_order(self.game), ['z_base', 'a_patch'])
        cat = self.catalog(patch, base)
        self.assertEqual(cat.problems, [])
        self.assertEqual(cat.starts['z_start'].find('player').get('money'), '99')

    def test_a_mods_failed_operation_is_skipped_not_the_catalog(self):
        bad = loose_mod(self.mods / 'b_bad', 'ws_b', {
            'libraries/gamestarts.xml': diff('<replace sel="/gamestarts/gamestart[@id=\'no_such\']/@money">1</replace>',
                                             add_starts(start('bad_but_kept', 'Kept'))),
            'md/broken.xml': '<mdscript name="x"><cues>'})
        good = loose_mod(self.mods / 'c_good', 'ws_c', {
            'libraries/gamestarts.xml': diff(add_starts(start('good_start', 'Good')))})
        cat = self.catalog(bad, good)
        self.assertEqual(len(cat.problems), 2)                               # the failed operation, the unreadable script
        self.assertIn('bad_but_kept', cat.starts)
        self.assertIn('good_start', cat.starts)
        self.assertIn('alpha_start', cat.starts)

    def test_a_start_this_reader_cannot_read_is_listed_greyed_with_the_reason(self):
        mod = loose_mod(self.mods / 'stand_in_odd', 'ws_o', {
            'libraries/gamestarts.xml': diff(add_starts(start('odd_start', 'Odd', money='lots'), group='og'))})
        rows, refused = found = self.table(mod)
        self.assertNotIn('odd_start', [r['id'] for r in rows])
        self.assertIn('could not be read', refused['odd_start'])
        self.assertIn('odd_start', found.listed)                             # its group is in the menu: shown greyed

    def test_the_stock_data_stays_strict(self):
        pack(self.game / 'extensions/ego_dlc_split/ext_01.cat',
             [('libraries/gamestarts.xml', diff('<remove sel="/gamestarts/gamestart[@id=\'nope\']"/>'))])
        with self.assertRaises(gamestarts.CatalogError):
            self.catalog()

    def test_only_the_menus_starts_are_shown_greyed(self):
        hidden = loose_mod(self.mods / 'stand_in_tests', 'ws_t', {
            'libraries/gamestarts.xml': diff(add_starts(start('dev_test', 'Dev', money='x', group='999')))})
        rows, refused = found = self.table(hidden)
        self.assertIn('dev_test', refused)                                    # known, with its reason
        self.assertNotIn('dev_test', found.listed)                            # but not a start X4's own menu lists
        starts = hoststarts.Starts(lambda: found, log=lambda text: None).start()
        starts.wait(5)
        self.assertNotIn('dev_test', [g['id'] for g in starts.greyed()])

    def test_without_mods_the_layers_are_the_stock_ones(self):
        self.assertEqual([e for e, _ in gamedata.layers(self.game)], ['ego_dlc_split'])
        self.assertEqual(gamedata.extra_order(self.game), [])


GAMESTART_ID = re.compile(r'<gamestart\b[^>]*?\bid\s*=\s*"([^"]+)"', re.S)
XML_COMMENT = re.compile(r'<!--.*?-->', re.S)


@unittest.skipUnless(os.environ.get('X4LS_TEST_REAL_GAME') and os.environ.get('X4LS_TEST_REAL_MODS'),
                     'needs X4LS_TEST_REAL_GAME (an X4 9.00 installation or view) and X4LS_TEST_REAL_MODS (mod folders)')
class RealFilesTests(unittest.TestCase):
    """Every start a real mod's own files add (its gamestarts file as X4 reads it: loose, else its catalogs) is in the
    Host form's table, named, from that mod; read-only."""

    def test_every_start_of_each_mod_is_discovered(self):
        """Each mod On alone (a mod may replace the whole start list, as a total conversion does: X4 then shows only
        its starts, so mods are checked one at a time)."""
        game = Path(os.environ['X4LS_TEST_REAL_GAME'])
        folders = [Path(p) for p in os.environ['X4LS_TEST_REAL_MODS'].split(',') if p.strip()]
        cache = Path(os.environ.get('X4LS_TEST_REAL_CACHE') or tempfile.mkdtemp())
        with mock.patch.dict(os.environ):
            for name in [k for k in os.environ if k.startswith(('X4LS_', 'X4MP_', 'X4LAN_'))]:
                os.environ.pop(name, None)
            mods.activate([])
            stock = set(newsession.catalog(game, cache, log=lambda text: None).starts)
        for folder in folders:
            with mock.patch.dict(os.environ):
                for name in [k for k in os.environ if k.startswith(('X4LS_', 'X4MP_', 'X4LAN_'))]:
                    os.environ.pop(name, None)
                mods.activate([mods.mod_entry(folder, folder.name)])
                rows, refused = found = hoststarts.load(game, cache, log=lambda text: None)
                cat = newsession.catalog(game, cache, log=lambda text: None)
            listed = {r['id']: r for r in rows}
            own = set()
            loose = folder / 'libraries' / 'gamestarts.xml'
            texts = [loose.read_text(encoding='utf-8', errors='replace')] if loose.is_file() else []
            if not texts:
                for c in sorted(folder.glob('ext_[0-9][0-9].cat')):
                    data = gamedata._catalog_file([c], ['libraries/gamestarts.xml'])
                    if data:
                        texts.append(data.decode('utf-8', 'replace'))
            for text in texts:
                own |= set(GAMESTART_ID.findall(XML_COMMENT.sub('', text)))   # a start in a comment is none
            with self.subTest(mod=folder.name):
                self.assertTrue(own, 'the mod adds no start')
                for sid in own:
                    self.assertTrue(sid in listed or sid in refused, sid)
                    if sid not in stock:   # a replaced start list may name the game's own starts again
                        self.assertEqual(cat.origins().get(sid), folder.name)
                    self.assertNotEqual(found.labels.get(sid), sid)        # its own name, not its id

if __name__ == '__main__':
    unittest.main()
