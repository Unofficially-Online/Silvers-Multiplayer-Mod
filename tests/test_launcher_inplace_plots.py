"""netlobby's take in place between two story sessions: the running form's plot copies make way for the next form's
(11 Dec: the owner's Continue after a story game was refused with 'a plot copy never replaces a file' and X4 started
again; the same refusal hit every in-place resync of a story game, host and joiners). Synthetic extension folders; the
copies' writer is native_gate_plot_copies.write itself, called the way extension.plot_copies calls it."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tools' / 'dev'))
from lockstep.launcher import extension, netlobby  # noqa: E402
import native_gate_plot_copies as copies  # noqa: E402

COPY = 'md/x4lan_plot_story_p2.xml'        # both sessions' copy (the same story, the same slot)
OLD_ONLY = 'md/x4lan_plot_hq_p2.xml'       # a copy only the running form has
BASE_FILES = ('content.xml', 'ui/base.lua')  # the extension's own files, no form's


def files_of(folder):
    return {p.relative_to(folder).as_posix() for p in Path(folder).rglob('*') if p.is_file()}


def plot_copies_of(names):
    """extension.plot_copies for a session whose recipe gives these copies."""
    def plot_copies(overlay, target, game, cache=None):
        try:
            return copies.write({name: '<new/>' for name in names}, target)
        except copies.PlotError as error:
            raise SystemExit(f'plot copies: {error}') from None
    return plot_copies


class TakeWithPlotCopies(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.target = root / 'view' / 'extensions' / 'x4_lan_lab'
        (self.target / 'md').mkdir(parents=True)
        (self.target / 'ui').mkdir()
        for name in BASE_FILES:
            (self.target / name).write_text('<base/>', encoding='utf-8')
        for name in (COPY, OLD_ONLY):   # the running form's copies (the X4 started with the story game before)
            (self.target / name).write_text('<old/>', encoding='utf-8')
        (self.target / 'md' / 'x4lan_story.xml').write_text('<old-story/>', encoding='utf-8')
        self.overlay = root / 'overlay'
        (self.overlay / 'md').mkdir(parents=True)
        (self.overlay / 'md' / 'x4lan_story.xml').write_text('<new-story/>', encoding='utf-8')
        game = netlobby.LobbyGame.__new__(netlobby.LobbyGame)
        game.target, game.view, game.seed = self.target, root / 'view', 7
        game.start_files = files_of(self.target)
        game.form_files = {COPY, OLD_ONLY, 'md/x4lan_story.xml'}
        self.game = game
        self.fresh = root / 'fresh'   # a fresh install of the new form: the base, the overlay, then its copies

    def tearDown(self):
        self.tmp.cleanup()

    def fresh_install(self, names):
        for name in BASE_FILES:
            (self.fresh / name).parent.mkdir(parents=True, exist_ok=True)
            (self.fresh / name).write_text('<base/>', encoding='utf-8')
        for name in netlobby.overlay_install_files(self.overlay):
            (self.fresh / name).parent.mkdir(parents=True, exist_ok=True)
            (self.fresh / name).write_bytes((self.overlay / name).read_bytes())
        plot_copies_of(names)(self.overlay, self.fresh, None)
        return files_of(self.fresh)

    def take(self, names):
        with mock.patch.object(extension, 'plot_copies', plot_copies_of(names)), \
                mock.patch.object(netlobby.lobby, 'overlay_files', lambda overlay: []):
            return self.game.install_in_place(self.overlay, 7)

    def test_same_copy_name_is_taken_in_place(self):
        self.take([COPY])   # refused before the fix: SystemExit 'plot copies: ... a plot copy never replaces a file'
        self.assertEqual((self.target / COPY).read_text(encoding='utf-8'), '<new/>')
        self.assertFalse((self.target / OLD_ONLY).exists())   # a copy the next form has not: gone
        self.assertEqual((self.target / 'md' / 'x4lan_story.xml').read_text(encoding='utf-8'), '<new-story/>')
        self.assertEqual(self.game.form_files, {COPY, 'md/x4lan_story.xml'})
        self.assertEqual(files_of(self.target), self.fresh_install([COPY]))   # the very files of a fresh install

    def test_twice_in_a_row(self):   # resync after resync: the second take has the first take's copies
        self.take([COPY])
        self.take([COPY])
        self.assertEqual(files_of(self.target), self.fresh_install([COPY]))

    def test_a_form_without_copies_leaves_none(self):
        self.take([])
        self.assertEqual(files_of(self.target), self.fresh_install([]))

    def test_a_file_that_is_no_copy_of_the_form_still_refuses(self):
        (self.target / 'md' / 'x4lan_plot_other_p3.xml').write_text('<foreign/>', encoding='utf-8')
        with self.assertRaises(SystemExit):
            self.take(['md/x4lan_plot_other_p3.xml'])
        self.assertEqual((self.target / 'md' / 'x4lan_plot_other_p3.xml').read_text(encoding='utf-8'), '<foreign/>')


if __name__ == '__main__':
    unittest.main()
