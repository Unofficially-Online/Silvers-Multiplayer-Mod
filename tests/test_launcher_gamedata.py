"""The game data cache (gamedata.unpack) when several processes use it: one tree per set of catalogs, unpacked beside
its place and renamed in whole, so a reader never sees a half-unpacked tree and two builders never break each other
(live 3 Dec 2026: WinError 145 in the lobby, a half-unpacked tree in the helper). Synthetic catalogs only."""
from pathlib import Path
import json
import os
import sys
import tempfile
import threading
import time
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import game, gamedata  # noqa: E402
from test_launcher_newsession import fake_game, pack  # noqa: E402


def leftovers(cache):
    return sorted(p.name for p in Path(cache).iterdir() if p.name.startswith((gamedata.BUILD_PREFIX, gamedata.OLD_PREFIX)))


def trees(cache):
    return sorted(p.name for p in Path(cache).iterdir() if gamedata.KEY.fullmatch(p.name))


class CacheTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(gamedata.remove, self.tmp)
        self.game = fake_game(self.tmp / 'game')
        self.cache = self.tmp / 'cache'
        self.lines = []

    def unpack(self, game=None):
        return gamedata.unpack(game or self.game, self.cache, self.lines.append)

    def view_without_split(self):
        """A copy of the game without one DLC (another installation, or a view under another X4LS_DLC_OFF): other catalogs."""
        view = self.tmp / 'view'
        for cat in self.game.glob('*.*'):
            (view / cat.name).parent.mkdir(parents=True, exist_ok=True)
            (view / cat.name).write_bytes(cat.read_bytes())
            os.utime(view / cat.name, (cat.stat().st_mtime, cat.stat().st_mtime))
        return view

    def test_the_game_and_a_view_without_a_dlc_keep_a_tree_each(self):
        full, view = self.unpack(), self.unpack(self.view_without_split())
        self.assertNotEqual(full, view)
        self.assertTrue((full / 'ego_dlc_split/md/other.xml').is_file())
        self.assertFalse((view / 'ego_dlc_split').exists())
        for _ in range(3):   # the helper and the lobby in turn: nothing is unpacked again, nothing removed
            self.assertEqual(self.unpack(), full)
            self.assertEqual(self.unpack(self.tmp / 'view'), view)
        self.assertEqual(len(self.lines), 2)
        self.assertTrue((full / 'ego_dlc_split/md/other.xml').is_file())
        self.assertEqual(leftovers(self.cache), [])

    def test_a_dlc_no_client_runs_is_no_game_data_so_the_game_and_its_view_share_a_tree(self):
        # p2-all f422d87c with these trees: X4LS_DLC_OFF set, the installation (the helper) and the view without the DLC
        # (the lobby) read the same catalogs: one tree, unpacked once (3 Dec 2026: the two rebuilt the cache in turn)
        with mock.patch.object(game, 'NOT_IN_VIEWS', game.NOT_IN_VIEWS | {'ego_dlc_split'}):
            full, view = self.unpack(), self.unpack(self.view_without_split())
            self.assertEqual(full, view)
            self.assertFalse((full / 'ego_dlc_split').exists())
            self.assertEqual(self.unpack(), full)
        self.assertEqual(len(self.lines), 1)
        self.assertEqual(trees(self.cache), [full.name])
        self.assertNotEqual(self.unpack(), full)   # the DLC back in the game data: a tree of its own beside it
        self.assertEqual(len(trees(self.cache)), 2)

    def test_a_reader_never_sees_a_half_unpacked_tree(self):
        seen = []
        real = gamedata.write_tree

        def slow(found, folder, files=()):
            count = real(found, folder, files)
            # unpacked but not yet in place: another process finds no tree under the key, not this half one
            stamp = json.loads(json.dumps([[e, c.name, c.stat().st_size, int(c.stat().st_mtime), c.with_suffix('.dat').stat().st_size]
                                           for e, c in gamedata.catalogs(self.game)]))
            seen.append((self.cache / gamedata.tree_key(stamp)).exists())
            return count
        with mock.patch.object(gamedata, 'write_tree', slow):
            tree = self.unpack()
        self.assertEqual(seen, [False])
        self.assertTrue(gamedata.complete(tree, json.loads((tree / gamedata.STAMP).read_text())))

    def test_two_builders_at_once_the_second_takes_the_first_ones_tree(self):
        real, others = gamedata.place, []

        def first_elsewhere(build, tree, stamp, *args):
            if not others:   # another process unpacks the same catalogs and puts its tree in place first
                with mock.patch.object(gamedata, 'place', real):
                    others.append(gamedata.unpack(self.game, self.cache, self.lines.append))
            return real(build, tree, stamp, *args)
        with mock.patch.object(gamedata, 'place', first_elsewhere):
            tree = self.unpack()
        self.assertEqual(tree, others[0])
        self.assertEqual(len(self.lines), 1)                     # only the one that put it in place says so
        self.assertEqual(trees(self.cache), [tree.name])
        self.assertEqual(leftovers(self.cache), [])               # the second build was dropped
        self.assertTrue((tree / 'base/md/gs_alpha.xml').is_file())

    def test_many_threads_at_once(self):
        results, errors = [], []

        def run():
            try:
                results.append(gamedata.unpack(self.game, self.cache, lambda *_: None))
            except Exception as error:   # noqa: BLE001 - every failure is the test's
                errors.append(error)
        threads = [threading.Thread(target=run) for _ in range(6)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join(60)
        self.assertEqual(errors, [])
        self.assertEqual(len(set(results)), 1)
        self.assertEqual(trees(self.cache), [results[0].name])
        self.assertEqual(leftovers(self.cache), [])
        self.assertTrue((results[0] / 'base/libraries/gamestarts.xml').is_file())

    def test_a_failed_build_leaves_nothing(self):
        with mock.patch.object(gamedata, 'write_tree', side_effect=OSError('disk full')):
            with self.assertRaises(OSError):
                self.unpack()
        self.assertEqual(trees(self.cache), [])
        self.assertEqual(leftovers(self.cache), [])
        self.assertTrue((self.unpack() / gamedata.STAMP).is_file())   # the next one unpacks it

    def test_a_damaged_tree_is_put_aside_and_unpacked_again(self):
        tree = self.unpack()
        (tree / gamedata.STAMP).unlink()                          # removed by hand, in part
        (tree / 'base/md/gs_alpha.xml').unlink()
        again = self.unpack()
        self.assertEqual(again, tree)
        self.assertTrue((tree / 'base/md/gs_alpha.xml').is_file())
        self.assertEqual(len(self.lines), 2)

    def test_a_new_tree_beside_a_tree_a_reader_holds(self):
        old = self.unpack()
        with open(old / 'base/md/gs_alpha.xml', 'rb') as held:   # a reader in the middle of the old tree
            pack(self.game / 'extensions/ego_dlc_split/subst_01.cat', [('md/gs_station.xml', '<mdscript name="Subst"/>')])
            new = self.unpack()                                   # until 0.25.2: rmtree of the cache, WinError 145
            with mock.patch.object(gamedata, 'KEEP_TREES', 1):    # the held tree is due to go: it stays while held
                gamedata.prune(self.cache, new, now=time.time() + 10 * gamedata.UNUSED_S)
            self.assertTrue(held.read())
        self.assertEqual((new / 'base/md/gs_station.xml').read_text(encoding='utf-8'), '<mdscript name="Subst"/>')

    def test_the_flat_cache_of_before_is_removed_and_tools_find_the_tree(self):
        self.cache.mkdir()
        (self.cache / 'base/md').mkdir(parents=True)
        (self.cache / 'base/md/old.xml').write_text('<mdscript/>')
        (self.cache / 'ego_dlc_split').mkdir()
        (self.cache / gamedata.STAMP).write_text(json.dumps([['base', '01.cat', 1, 1, 1], ['ego_dlc_split', 'ext_01.cat', 1, 1, 1]]))
        self.assertEqual(gamedata.current(self.cache), self.cache)   # a tool given the flat cache reads it as it is
        tree = self.unpack()
        self.assertEqual(sorted(p.name for p in self.cache.iterdir() if not p.name.startswith('.')), [tree.name])
        self.assertEqual(gamedata.current(self.cache), tree)
        self.assertEqual(gamedata.current(tree), tree)
        empty = self.tmp / 'empty'
        self.assertEqual(gamedata.current(empty), empty)

    def test_a_tool_reads_the_tree_with_the_most_dlcs(self):
        def tree(key, parts, when):
            folder = self.cache / key
            (folder / 'base/md').mkdir(parents=True)
            (folder / gamedata.STAMP).write_text(json.dumps([[part, '01.cat', 1, 1, 1] for part in parts]))
            os.utime(folder / gamedata.STAMP, (when, when))
            return folder
        full = tree('0' * 16, ['base', 'ego_dlc_mini_01', 'ego_dlc_split'], 1700000000)
        tree('1' * 16, ['base', 'ego_dlc_split'], 1700000100)   # used last (a continue's), without the mini DLC
        self.assertEqual(gamedata.current(self.cache), full)
        newer = tree('2' * 16, ['base', 'ego_dlc_mini_01', 'ego_dlc_split'], 1700000200)
        self.assertEqual(gamedata.current(self.cache), newer)   # of trees as full, the most recently used
        (self.cache / ('3' * 16)).mkdir()
        (self.cache / ('3' * 16) / gamedata.STAMP).write_text('not json')
        self.assertEqual(gamedata.current(self.cache), newer)

    def test_old_trees_and_left_builds_go_in_time(self):
        made = []
        for n in range(6):   # six game updates
            pack(self.game / '03.cat', [(f'md/update{n}.xml', '<mdscript/>')])
            os.utime(self.game / '03.cat', (1700000000 + n, 1700000000 + n))
            made.append(self.unpack())
        stale = self.cache / f'{gamedata.BUILD_PREFIX}0123456789abcdef-1-dead'
        stale.mkdir()
        fresh = self.cache / f'{gamedata.BUILD_PREFIX}0123456789abcdef-2-beef'
        fresh.mkdir()
        old = time.time() - 2 * gamedata.UNUSED_S
        for n, tree in enumerate(made[:-1]):   # the older the update, the longer unused
            os.utime(tree / gamedata.STAMP, (old - 60 * (5 - n), old - 60 * (5 - n)))
        os.utime(stale, (old, old))
        gamedata.prune(self.cache, made[-1])
        self.assertEqual(trees(self.cache), sorted(t.name for t in made[-gamedata.KEEP_TREES:]))
        self.assertEqual(leftovers(self.cache), [fresh.name])     # another process's build in progress stays


if __name__ == '__main__':
    unittest.main()
