"""Test universes (x4ls --universe tiny|small, src/lockstep/launcher/universe.py; tools/dev/small_universe.py): the galaxy
diff made from X4's galaxy, the extensions in tests/fixtures/universes, how a view and a profile take one, and how a
session follows its save's universe. Synthetic galaxies and saves; the comparison with the installed game needs
X4LAN_X4_GAME (an X4 9.00 installation, read only)."""
import gzip
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tools/dev'))
from lockstep.launcher import game, profile, universe  # noqa: E402
import small_universe  # noqa: E402

BASE = b'''<?xml version="1.0" encoding="utf-8"?>
<macros>
  <macro name="XU_EP2_universe_macro" class="galaxy">
    <component ref="standardgalaxy" />
    <connections>
      <connection name="Cluster_01_connection" ref="clusters"><macro ref="Cluster_01_macro" connection="galaxy" /></connection>
      <connection name="Cluster_14_connection" ref="clusters"><macro ref="Cluster_14_macro" connection="galaxy" /></connection>
      <connection name="Cluster_07_connection" ref="clusters"><macro ref="Cluster_07_macro" connection="galaxy" /></connection>
      <!-- <connection name="Cluster_99_connection" ref="clusters"><macro ref="Cluster_99_macro" connection="galaxy" /></connection> -->
      <connection name="ClusterGate014To007" ref="destination" path="../Cluster_14_connection/Cluster_14_Sector001_connection/Zone001_Cluster_14_Sector001_connection/connection_ClusterGate014To007">
        <macro connection="destination" path="../../../../../Cluster_07_connection/Cluster_07_Sector001_connection/Zone002_Cluster_07_Sector001_connection/connection_ClusterGate007To014" />
      </connection>
      <connection name="ClusterGate001To014" ref="destination" path="../Cluster_01_connection/Cluster_01_Sector001_connection/Zone003_Cluster_01_Sector001_connection/connection_ClusterGate001To014">
        <macro connection="destination" path="../../../../../Cluster_14_connection/Cluster_14_Sector001_connection/Zone004_Cluster_14_Sector001_connection/connection_ClusterGate014To001" />
      </connection>
    </connections>
  </macro>
</macros>
'''
DLC = b'''<?xml version="1.0" encoding="utf-8"?>
<diff>
  <add sel="/macros/macro[@name='XU_EP2_universe_macro']/connections">
    <connection name="Cluster_101_connection" ref="clusters"><macro ref="Cluster_101_macro" connection="galaxy" /></connection>
    <connection name="ClusterGate101To014" ref="destination" path="../Cluster_101_connection/Cluster_101_Sector001_connection/Zone001_Cluster_101_Sector001_connection/connection_ClusterGate101To014">
      <macro connection="destination" path="../../../../../Cluster_14_connection/Cluster_14_Sector001_connection/Zone005_Cluster_14_Sector001_connection/connection_ClusterGate014To101" />
    </connection>
  </add>
</diff>
'''
SAVE = ('<?xml version="1.0" encoding="UTF-8"?>\n<savegame>\n<info>\n<save name="x" date="1"/>\n'
        '<game id="X4" version="900" build="611726" start="x4ep1_gamestart_terran1"/>\n<patches>\n{rows}'
        '<patch extension="ego_dlc_split" version="900" name="Split Vendetta"/>\n<history>\n{history}</history>\n</patches>\n'
        '</info>\n<universe>\n')
ROW = '<patch extension="x4mp_universe_{}" version="100" name="X4 Online test universe: {}"/>\n'


def write_save(path, rows='', history=''):
    with gzip.open(path, 'wt', encoding='utf-8') as out:
        out.write(SAVE.format(rows=rows, history=history) + '<component/>\n</universe>\n</savegame>\n')
    return path


class GalaxyDiff(unittest.TestCase):
    def parts(self):
        return small_universe.galaxy_parts([('base', BASE), ('ego_dlc_terran', DLC)])

    def test_the_galaxy_and_every_dlc_addition_are_read(self):
        clusters, links = self.parts()
        self.assertEqual(clusters, {1: 'Cluster_01_connection', 14: 'Cluster_14_connection', 7: 'Cluster_07_connection',
                                    101: 'Cluster_101_connection'})   # the commented-out cluster is no cluster
        self.assertEqual(links, {'ClusterGate014To007': (14, 7), 'ClusterGate001To014': (1, 14), 'ClusterGate101To014': (101, 14)})

    def test_removed_clusters_take_their_links_with_them(self):
        clusters, links = self.parts()
        with mock.patch.dict(small_universe.SIZES, {'t': {14: 'a', 101: 'b'}}):
            text, removed, cut = small_universe.galaxy_diff('t', {14, 101}, clusters, links)
        self.assertEqual(removed, [1, 7])
        self.assertEqual(cut, ['ClusterGate001To014', 'ClusterGate014To007'])   # the link 101-14 stays
        diff = ET.fromstring(text.encode())
        self.assertEqual(diff.tag, 'diff')
        sels = [op.get('sel') for op in diff]
        self.assertTrue(all(op.tag == 'remove' and op.get('silent') == 'true' for op in diff))
        self.assertEqual(sels, ["/macros/macro[@name='XU_EP2_universe_macro']/connections/connection[@name='%s']" % n
                                for n in ('Cluster_01_connection', 'Cluster_07_connection', 'ClusterGate001To014', 'ClusterGate014To007')])

    def test_a_dlc_that_removes_from_the_galaxy_is_not_guessed_around(self):
        odd = b'<diff><remove sel="/macros/macro[@name=\'XU_EP2_universe_macro\']/connections/connection[1]"/></diff>'
        with self.assertRaisesRegex(SystemExit, 'not expected'):
            small_universe.galaxy_parts([('base', BASE), ('x', odd)])

    def test_tiny_is_inside_small(self):
        self.assertLess(set(small_universe.TINY), set(small_universe.SMALL))

    def test_a_start_outside_the_universe_is_refused(self):
        with mock.patch.dict(os.environ, {universe.ENV: 'tiny'}):
            self.assertIsNone(universe.refusal('cluster_101_sector001_macro'))           # Mars: the cadet start
            self.assertIsNone(universe.refusal('zone001_cluster_23_sector001_macro'))    # Sacred Relic: discover
            self.assertIn('outside the test universe tiny', universe.refusal('zone001_cluster_47_sector001_macro'))
            self.assertIsNone(universe.refusal('zone001_cluster_47_sector001_macro', 'small'))   # fight: in small
        with mock.patch.dict(os.environ, {universe.ENV: ''}):
            self.assertIsNone(universe.refusal('zone001_cluster_47_sector001_macro'))    # the full galaxy has every start


class Fixtures(unittest.TestCase):
    """The extensions as committed: what a test client links."""

    def test_each_size_is_a_save_bound_extension_off_by_default_after_every_dlc(self):
        for size, keep in small_universe.SIZES.items():
            folder = universe.folder(size)
            content = ET.parse(folder / 'content.xml').getroot()
            self.assertEqual((content.get('id'), content.get('save'), content.get('enabled')), (f'x4mp_universe_{size}', '1', '0'))
            self.assertEqual({d.get('id') for d in content.iter('dependency')}, set(small_universe.DLCS))
            self.assertTrue(all(d.get('optional') == 'true' for d in content.iter('dependency')))
            diff = ET.parse(folder / small_universe.GALAXY_FILE).getroot()
            removed = {int(small_universe.CLUSTER.search(op.get('sel')).group(1)) for op in diff
                       if small_universe.CLUSTER.search(op.get('sel')) and 'ClusterGate' not in op.get('sel')}
            self.assertFalse(removed & set(keep), size)              # no kept cluster is removed
            self.assertGreater(len(removed), 90, size)               # most of the galaxy is

    def test_the_universes_are_left_out_of_a_release_kit(self):
        sys.path.insert(0, str(ROOT / 'tools'))
        import make_release_kit
        self.assertEqual(universe.FOLDERS.relative_to(ROOT).parts[0], 'tests')
        self.assertIn('tests', make_release_kit.REPO_LEFT_OUT)

    @unittest.skipUnless(os.environ.get('X4LAN_X4_GAME'), 'set X4LAN_X4_GAME to an X4 9.00 installation (read only)')
    def test_the_fixtures_are_what_the_installed_game_gives(self):
        self.assertEqual(small_universe.main(['--game', os.environ['X4LAN_X4_GAME'], '--check']), 0)


class Views(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.install = self.root / 'game'
        (self.install / 'extensions/ego_dlc_split').mkdir(parents=True)
        (self.install / 'extensions/ego_dlc_split/content.xml').write_text('<content id="ego_dlc_split" version="900"/>')
        (self.install / 'X4.exe').write_text('exe')
        self.env = mock.patch.dict(os.environ, {game.EXTRA_ENV: '', universe.ENV: ''})
        self.env.start()

    def tearDown(self):
        self.env.stop()
        self.tmp.cleanup()

    def view(self, links):
        return game.create_view(self.install, self.root / 'lanes/c1', junction=lambda target, link: (links.append((Path(target), link.name)), link.mkdir()))

    def test_the_full_galaxy_links_no_universe(self):
        links = []
        view = self.view(links)
        self.assertEqual([name for _, name in links if name.startswith('x4mp_')], [])
        self.assertEqual(game.dlc_ids(view), ['ego_dlc_split'])

    def test_a_universe_is_linked_from_the_checkout_and_enabled_by_its_id(self):
        universe.choose('small')
        links = []
        view = self.view(links)
        self.assertIn((universe.folder('small'), 'x4mp_universe_small'), links)
        (view / 'extensions/x4mp_universe_small/content.xml').write_text((universe.folder('small') / 'content.xml').read_text())
        self.assertEqual(game.dlc_ids(view), ['ego_dlc_split', 'x4mp_universe_small'])
        self.assertIn('<extension id="x4mp_universe_small" enabled="true" />', profile.content_xml(game.dlc_ids(view)))

    def test_an_extra_extension_may_be_named_by_its_path(self):
        mod = self.root / 'mods/some_mod'
        mod.mkdir(parents=True)
        (mod / 'content.xml').write_text('<content id="Some Mod" version="1"/>')
        os.environ[game.EXTRA_ENV] = str(mod)
        links = []
        view = self.view(links)
        self.assertIn((mod, 'some_mod'), links)
        (view / 'extensions/some_mod/content.xml').write_text('<content id="Some Mod" version="1"/>')
        self.assertEqual(game.dlc_ids(view), ['ego_dlc_split', 'Some Mod', 'some_mod'])

    def test_an_unknown_universe_is_refused(self):
        with self.assertRaisesRegex(SystemExit, 'one of tiny, small'):
            universe.choose('huge')
        with mock.patch.object(universe, 'FOLDERS', self.root / 'none'), self.assertRaisesRegex(SystemExit, 'never in a release kit'):
            universe.choose('tiny')


class FollowTheSave(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.env = mock.patch.dict(os.environ, {universe.ENV: ''})
        self.env.start()

    def tearDown(self):
        self.env.stop()
        self.tmp.cleanup()

    def test_a_save_names_its_universe_in_its_patches_not_its_history(self):
        self.assertEqual(universe.of_save(write_save(self.root / 'a.xml.gz', ROW.format('small', 'small'))), 'small')
        self.assertIsNone(universe.of_save(write_save(self.root / 'b.xml.gz')))
        self.assertIsNone(universe.of_save(write_save(self.root / 'c.xml.gz', history=ROW.format('tiny', 'tiny'))))
        self.assertIsNone(universe.of_save(self.root / 'missing.xml.gz'))

    def test_a_session_runs_its_saves_universe(self):
        save = write_save(self.root / 's.xml.gz', ROW.format('tiny', 'tiny'))
        self.assertEqual(universe.follow_save(save, log=lambda *_: None), 'tiny')
        self.assertEqual(universe.current(), 'tiny')

    def test_another_universe_than_the_saves_is_refused(self):
        small = write_save(self.root / 's.xml.gz', ROW.format('small', 'small'))
        full = write_save(self.root / 'f.xml.gz')
        universe.choose('tiny')
        with self.assertRaisesRegex(SystemExit, 'a save of the small galaxy'):
            universe.follow_save(small, log=lambda *_: None)
        with self.assertRaisesRegex(SystemExit, 'a save of the full galaxy'):
            universe.follow_save(full, log=lambda *_: None)
        universe.choose('full')
        with self.assertRaisesRegex(SystemExit, 'asks for full'):
            universe.follow_save(small, log=lambda *_: None)
        self.assertIsNone(universe.follow_save(full, log=lambda *_: None))

    def test_a_universe_this_checkout_does_not_have_is_refused(self):
        save = write_save(self.root / 'h.xml.gz', ROW.format('huge', 'huge'))
        with self.assertRaisesRegex(SystemExit, 'does not have'):
            universe.follow_save(save, log=lambda *_: None)


if __name__ == '__main__':
    unittest.main()
