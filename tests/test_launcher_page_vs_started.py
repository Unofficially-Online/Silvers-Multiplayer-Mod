"""A session taken in place by an X4 that started on the Multiplayer page (netlobby.install_page_only, then
LobbyGame.install_in_place) against the same session's X4 started with it (lobby.install_lobby -> extension.compose):
the two extensions must hold the very same files, byte for byte, but the session's lobby config (18 Dec: the page's
extension had no figure macros, libraries/character_macros.xml; a joiner's walking-player bodies then took other
created IDs than the host's and every fresh two-player game split at its first world check, step 1800). And the guard:
a take in place whose X4 started without a start-only file the session needs is refused, and X4 starts again with the
session. Synthetic game data (a fake library cache) and a synthetic overlay; X4 is not run."""
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import extension, gamedata, lobby, netlobby  # noqa: E402

COMPONENTS = """<components>
  <component name="character_player_argon_male_01" class="player"><size/></component>
  <component name="character_argon_male_01" class="npc"><size/></component>
</components>"""
MACROS = """<macros>
  <macro name="character_player_discover_macro" class="player">
    <component ref="character_player_argon_male_01" />
    <properties><identification race="argon" female="false" />
      <models><model type="head" ref="assets/characters/argon/heads/h1" /></models></properties>
  </macro>
  <macro name="character_player_story_macro" class="player">
    <component ref="character_player_argon_male_01" />
    <properties><models><model type="head" ref="assets/characters/argon/heads/h2" /></models></properties>
  </macro>
</macros>"""
SEED = netlobby.session.SESSION_SEED   # a fresh game's (Form.seed without a save)
SESSION_ONLY = {'ui/config.lua'}   # the session's own config: the lobby config either way, written again at the take


def write_overlay(path):
    files = {'ui/native_gate_probe.lua': 'print(1)\n', 'native/x4lan_gate_64.dll': 'MZ', 'md/x4lan_session.xml': '<mdscript/>',
             'aiscripts/x4lan_order.xml': '<aiscript/>', 'ui.xml.files': 'ui/native_gate_probe.lua\n',
             'ui/config.lua.append': 'X4LAN_CONFIG.port = @X4LANE_PORT@\nX4LAN_CONFIG.token = "@X4LANE_TOKEN@"\n'
                                     'X4LAN_CONFIG.slot = "@X4LANE_SLOT@"\nX4LAN_CONFIG.native_gate_clients = @X4LANE_CLIENTS@\n'}
    for name, text in files.items():
        (path / name).parent.mkdir(parents=True, exist_ok=True)
        (path / name).write_text(text)
    manifest = {name: hashlib.sha256((path / name).read_bytes()).hexdigest() for name in files}
    (path / 'x4lane-manifest.json').write_text(json.dumps(manifest))


def manifest(target):
    target = Path(target)
    return {p.relative_to(target).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in target.rglob('*') if p.is_file()}


def differences(a, b):
    """The files of two extensions that differ: {name: 'only started-with' / 'only in-place' / 'other bytes'}."""
    out = {}
    for name in sorted(set(a) | set(b)):
        if name in SESSION_ONLY or a.get(name) == b.get(name):
            continue
        out[name] = 'only started-with' if name not in b else 'only in-place' if name not in a else 'other bytes'
    return out


class Fixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.cache = self.root / 'gamedata' / 'tree'
        (self.cache / 'base' / 'libraries').mkdir(parents=True)
        (self.cache / 'base' / 'libraries' / 'character_components.xml').write_text(COMPONENTS, encoding='utf-8')
        (self.cache / 'base' / 'libraries' / 'character_macros.xml').write_text(MACROS, encoding='utf-8')
        self.overlay = self.root / 'overlay'
        write_overlay(self.overlay)
        self.unpack = mock.patch.object(gamedata, 'unpack', lambda game, cache, log=print: self.cache)
        self.unpack.start()

    def tearDown(self):
        self.unpack.stop()
        self.tmp.cleanup()

    def started_with(self, name='host'):
        """The X4 started with the session (LobbyGame.launch with a form): install_lobby, then the placeholders."""
        view = self.root / name
        target, _ = lobby.install_lobby(self.overlay, view / 'extensions', 2, 45863, False, False, netplay=True)
        netlobby.add_placeholders(target)
        return target

    def page_game(self, name='joiner'):
        """The X4 started on the Multiplayer page (LobbyGame.launch without a form), as LobbyGame keeps it."""
        view = self.root / name
        target, _ = netlobby.install_page_only(view / 'extensions')
        netlobby.add_placeholders(target)
        game = netlobby.LobbyGame.__new__(netlobby.LobbyGame)
        game.target, game.view, game.log = target, view, lambda text: None
        game.note_start(netlobby.Form())
        return game

    def take_in_place(self, game):
        game.install_in_place(self.overlay, SEED)
        return game.target


class PageVsStartedWith(Fixture):
    """THE CHECKER: IN-PLACE vs STARTED-WITH, file lists and hashes (it failed on 0.27.1 / d1a8ba0cc with
    {'libraries/character_macros.xml': 'only started-with'})."""

    def test_the_figure_macros_are_made_from_the_fake_game(self):   # else the comparison below proves nothing
        text = (self.started_with() / extension.FIGURE_MACROS).read_text(encoding='utf-8')
        self.assertIn('x4lan_figure_character_player_discover_macro', text)
        self.assertIn('x4lan_figure_character_player_story_macro', text)   # every start's, whatever the session

    def test_a_session_taken_in_place_has_the_files_of_an_x4_started_with_it(self):
        started = manifest(self.started_with())
        in_place = manifest(self.take_in_place(self.page_game()))
        self.assertEqual(differences(started, in_place), {})

    def test_the_page_alone_already_holds_every_start_only_file_a_session_gets(self):
        page = manifest(self.page_game().target)
        host = self.started_with()
        own = netlobby.overlay_install_files(self.overlay)
        for name, digest in manifest(host).items():
            if not netlobby.starts_late_ok(name, host / name) and name not in own:
                self.assertEqual(page.get(name), digest, name)


class Guard(Fixture):
    """The take in place compares what X4 started with against what the session needs (netlobby.started_with_refusal)."""

    def bare_page_game(self):
        """A page-started X4 of 0.27.1: started without the figure macros."""
        game = self.page_game('old-joiner')
        (game.target / extension.FIGURE_MACROS).unlink()
        game.note_start(netlobby.Form())
        return game

    def test_none_missing_takes_in_place(self):
        self.assertIsNone(self.page_game().refusal(self.overlay, SEED))

    def test_an_x4_started_with_another_session_takes_the_next_in_place(self):   # the host's kept X4, a Resync
        host = netlobby.LobbyGame.__new__(netlobby.LobbyGame)
        host.target, host.view = self.started_with(), self.root / 'host'
        host.note_start(netlobby.Form(self.overlay, None, 2))
        self.assertIsNone(host.refusal(self.overlay, SEED))

    def test_started_without_the_figure_macros_restarts_x4(self):
        why = self.bare_page_game().refusal(self.overlay, SEED)
        self.assertIsNotNone(why)
        self.assertTrue(why.startswith(netlobby.START_FILES_RESTART), why)
        self.assertIn(extension.FIGURE_MACROS, why)

    def test_other_figure_bytes_restart_x4(self):
        game = self.page_game('other')
        (self.cache / 'base' / 'libraries' / 'character_macros.xml').write_text(MACROS.replace('h2', 'h3'), encoding='utf-8')
        self.assertIn(extension.FIGURE_MACROS, game.refusal(self.overlay, SEED) or '')

    def test_figures_the_session_has_none_of_restart_x4_too(self):   # this X4 has them, the view now makes none
        game = self.page_game('none')
        with mock.patch.object(extension, 'figure_macros_text', lambda game, cache=None: ''):
            self.assertIn(extension.FIGURE_MACROS, game.refusal(self.overlay, SEED) or '')

    def test_take_says_the_restart_and_changes_nothing(self):
        game = self.bare_page_game()
        lines = []
        game.log, game.lock, game.leave, game.mods_key, game.o = lines.append, mock.MagicMock(), (), '', mock.Mock(show=False)
        game.proc = mock.Mock(pid=4242, poll=lambda: None)
        before = manifest(game.target)
        game.form = netlobby.Form()
        form = netlobby.Form(self.overlay, None, 2)
        with mock.patch.object(netlobby.mods, 'key', lambda: ''):
            self.assertFalse(game.take(form))
            self.assertTrue(game.restart_why(form).startswith(netlobby.START_FILES_RESTART))
        self.assertEqual(manifest(game.target), before)
        self.assertTrue(any(netlobby.START_FILES_RESTART in line for line in lines), lines)

    def test_a_drop_in_join_in_place_is_refused_the_same_way(self):
        game = self.bare_page_game()
        game.lock, game.proc = mock.MagicMock(), mock.Mock(pid=4242, poll=lambda: None)
        lines = []
        game.log = lines.append
        self.assertFalse(game.take_join(self.overlay, 2, 47000, '0' * 32, 2, '127.0.0.1', SEED))
        self.assertTrue(any(netlobby.START_FILES_RESTART in line for line in lines), lines)


if __name__ == '__main__':
    unittest.main()
