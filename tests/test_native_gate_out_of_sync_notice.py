"""A game out of sync tells every player so at once, and again, with what to do (the probe's
mp_menu.oos_watch, native_gate_probe.lua; docs/NETPLAY.md "Restart after a desync"). 9 Dec: a game continued after a
desync differed again from step 120, the host's launcher did not restart it, and both players played on in games that
differed with nothing on their screens. Synthetic: the probe's in-session block in LuaJIT (lupa), no X4."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import x4_widget_fake as fake  # noqa: E402
from test_native_gate_lobby_views import MP_BLOCK, SESSION  # noqa: E402

try:
    from lupa.luajit21 import LuaRuntime
except ImportError:   # pragma: no cover - the suite's other Lua tests need it as well
    LuaRuntime = None

SETUP = r"""
notices, chat = {}, {}
X4LAN_NATIVE_GATE_DEFAULTS = {notice = function(text) notices[#notices + 1] = text end}
X4LAN_CHAT = {started = true, notice = function(text, color, kind, show_s)
  chat[#chat + 1] = {text = text, color = color, kind = kind, show_s = show_s} end}
sync_text = 'age_ms=10 count=1 refused=0 view=1300|7|120|1|1:aa,2:bb||-|-'
gate.sync_view = function() return sync_text end
cfg = {slot = 'p2', native_gate_tick_hz = 30, host = '127.0.0.1', port = 47000, lobby = {files = {}, session = true}}
"""


@unittest.skipUnless(LuaRuntime, 'needs lupa (LuaJIT)')
class OutOfSyncNotice(unittest.TestCase):
    def setUp(self):
        lua = self.lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(SESSION + fake.WIDGETS + fake.MENU + '\nmenu.isStartmenu = false\n')
        lua.execute(SETUP)
        self.g = lua.globals()
        self.g.mp_menu = lua.execute(MP_BLOCK + '\nreturn mp_menu')   # (a local of the probe's chunk)
        self.g.mp_menu.OOS_CHECK_STEPS = 0   # these tests: a split that stays apart, told at once (the check: its own test)
        self.watch = self.g.mp_menu.oos_watch

    def chat(self):
        return [self.g.chat[i + 1].text for i in range(len(self.g.chat))]

    def slot(self, k, host=None):
        self.lua.execute(f"cfg.slot = 'p{k}'; cfg.native_gate_host_slot = {host or 'nil'}")

    def test_every_player_is_told_at_once_and_again_while_the_game_runs_apart(self):
        """9 Dec, the owner: nothing restarts by itself, so every player is told at once (not 25 s later) that the game
        is out of sync, that the host can resync when ready (the host: how; the others: ask the host) and what a resync
        does; again every 2 minutes, for as long as the session runs."""
        self.assertFalse(self.watch(100, 10))                      # no split known: nothing
        self.lua.execute('X4LAN_SYNCVIEW = {out_first = 120}')
        self.assertTrue(self.watch(100, 121))                      # at once
        text = self.chat()[-1]
        self.assertIn('OUT OF SYNC since step 120', text)
        self.assertIn('Waiting for the host to resync.', text)   # slot 2: a player
        self.assertIn('A resync saves the game and restarts it for everyone, about 4 minutes', text)
        self.assertNotIn('Stop playing', text)
        self.assertEqual((self.g.chat[1].color, self.g.chat[1].show_s), ('text_error', 45))
        self.assertEqual(list(self.g.notices.values())[-1], text)   # the probe's notice as well
        self.assertFalse(self.watch(219, 900))
        self.assertTrue(self.watch(220, 1500))                     # and again, every 2 minutes
        self.assertFalse(self.watch(339, 2000))
        self.assertTrue(self.watch(340, 2500))
        rows = [r for r in self.g.logs.values() if r.startswith('OOS_NOTICE')]
        self.assertEqual(rows, ['OOS_NOTICE first=120 count=1 save=- at=121', 'OOS_NOTICE first=120 count=2 save=- at=1500',
                                'OOS_NOTICE first=120 count=3 save=- at=2500'])

    def test_a_split_is_checked_first_and_one_that_heals_is_told_so_not_out_of_sync(self):
        """10 Dec, the owner's hand test: a conversation ended 11 steps apart, the digests differed for 12 steps and were
        equal again, and the notice had already said "will not come back together" (a 4-minute Resync for a 0.6 s
        difference). The first 60 steps of a split say "checking"; a split still apart then is told as before; one whose
        digests are equal again for 60 compared steps is told that, once, and the host may still resync."""
        m = self.g.mp_menu
        m.OOS_CHECK_STEPS = 60
        self.lua.execute("X4LAN_SYNCVIEW = {out_first = 130953}; sync_text = 'age_ms=10 count=1 refused=0 view=130958|6|130953|1|1:aa,2:bb||-|-'")
        self.assertTrue(self.watch(10, 130959))
        self.assertIn('checking whether they come back together', self.chat()[-1])
        self.assertNotIn('OUT OF SYNC', self.chat()[-1])
        self.assertEqual(m.page_line(5), 'The games differ at step 130953: checking whether they come back together')
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=130970|12|130953|0|1:cc,2:cc||-|-'")
        self.assertFalse(self.watch(11, 130971))                   # equal again: still checking, nothing more said
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=131012|12|130953|0|1:dd,2:dd||-|-'")
        self.assertFalse(self.watch(12, 131013))                   # past the 60 steps, equal for 42 only: waits
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=131031|12|130953|0|1:ee,2:ee||-|-'")
        self.assertTrue(self.watch(13, 131032))                    # equal for 61 compared steps: healed, told once
        text = self.chat()[-1]
        self.assertIn('differed for 12 steps from step 130953 and are equal again', text)
        self.assertIn('the host can still resync', text)
        self.assertNotIn('will not come back together', text)
        self.assertFalse(self.watch(200, 135000))                  # nothing again while it stays equal
        self.assertEqual(m.page_line(5), 'The games differed from step 130953 and are equal again; the host can still resync')
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=135010|13|130953|1|1:aa,2:bb||-|-'")
        self.assertTrue(self.watch(201, 135011))                   # it differs again: out of sync, as before
        self.assertIn('OUT OF SYNC since step 130953', self.chat()[-1])
        rows = [r for r in self.g.logs.values() if r.startswith('OOS_')]
        self.assertEqual([r.split(' ')[0] for r in rows], ['OOS_CHECKING', 'OOS_HEALED', 'OOS_NOTICE'])

    def test_a_split_that_stays_apart_is_told_after_the_check(self):
        """The owner's second case (10 Dec, step 3528): every step apart from the split on: "checking" at once, the
        out-of-sync notice when the 60 steps are over. Digests equal at single steps only (9 Dec) are no heal: told at
        the check's end at the latest."""
        m = self.g.mp_menu
        m.OOS_CHECK_STEPS = 60
        self.lua.execute("X4LAN_SYNCVIEW = {out_first = 3528}; sync_text = 'age_ms=10 count=1 refused=0 view=3534|7|3528|1|1:aa,2:bb||-|-'")
        self.assertTrue(self.watch(10, 3535))
        self.assertFalse(self.watch(11, 3587))
        self.assertTrue(self.watch(12, 3588))
        self.assertIn('OUT OF SYNC since step 3528', self.chat()[-1])
        self.setUp()
        m = self.g.mp_menu
        m.OOS_CHECK_STEPS = 60
        self.lua.execute("X4LAN_SYNCVIEW = {out_first = 120}; sync_text = 'age_ms=10 count=1 refused=0 view=200|30|120|0|1:aa,2:aa||-|-'")
        self.assertTrue(self.watch(10, 121))
        self.assertFalse(self.watch(11, 300))                      # equal at this step, a mismatch 0 steps ago
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=700|31|120|0|1:aa,2:aa||-|-'")
        self.assertFalse(self.watch(12, 701))
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=719|32|120|0|1:aa,2:aa||-|-'")
        self.assertTrue(self.watch(13, 720))                       # 600 steps on, still flickering: out of sync
        self.assertIn('OUT OF SYNC since step 120', self.chat()[-1])

    def test_slots_1_2_3_and_8_each_told_at_once_the_host_how_to_resync(self):
        for k, host, is_host in ((1, None, True), (2, None, False), (3, None, False), (8, None, False),
                                 (3, 3, True), (1, 3, False), (8, 8, True)):   # a continued game hosted by its player 3, 8
            with self.subTest(slot=k, host=host):
                self.setUp()
                self.slot(k, host)
                self.lua.execute('X4LAN_SYNCVIEW = {out_first = 5051}')
                self.assertTrue(self.watch(50, 5052))
                text = self.chat()[-1]
                self.assertIn('OUT OF SYNC since step 5051', text)
                if is_host:   # the installed app's game: its page's button, and the chat
                    self.assertIn('You are the host: to resync, Escape, Multiplayer session, Resync; or type /resync in the chat.', text)
                else:
                    self.assertIn('Waiting for the host to resync.', text)
                    self.assertNotIn('You are the host', text)

    def test_the_hosts_press_asks_a_save_now_and_the_restart_a_players_press_is_refused(self):
        """The host's Resync (the session page's button): a desync save asked at the press, even though the split's was
        asked already (the restart continues where the players are), then RESYNC to its launcher. Anyone else: refused."""
        self.lua.execute("""saves = {}
          ticklog.desync_save = function(step, tick) saves[#saves + 1] = step .. '@' .. tick return true end
          X4LAN_SYNCVIEW = {out_first = 120}""")
        self.g.mp_menu.watch = self.lua.eval('{desync_asked = 120}')   # the split's save was asked
        for k in (2, 3, 8):
            self.slot(k)
            self.assertEqual(self.g.X4LAN_RESYNC_UI.start(), (False, 'host_only'))
        self.assertEqual(len(self.g.saves), 0)
        self.assertFalse(any('LOBBY REQUEST RESYNC' in str(r) for r in self.g.requests.values()))
        self.slot(1)
        self.assertTrue(self.g.X4LAN_RESYNC_UI.start())
        self.assertEqual(list(self.g.saves.values()), ['120@1830'])
        self.assertIn('[X4LAN] LOBBY REQUEST RESYNC', list(self.g.requests.values()))
        self.assertTrue(any(r.startswith('RESYNC_PRESSED slot=1 ') for r in self.g.logs.values()))

    def test_the_hosts_press_in_sync_resyncs_once_and_a_called_off_one_says_the_game_goes_on(self):
        """10 Dec, the owner (stuck by a view bug in a game in sync) asked for /resync to work in a game in sync too. In
        sync the host's press asks the save (its notice says resync) and sends RESYNC; a second press before the launcher's
        word is ignored (no second save, no second request); a player's is refused. Called off in sync: the game goes on."""
        self.lua.execute("""saves = {}
          ticklog.desync_save = function(step, tick, why) saves[#saves + 1] = step .. '@' .. tick .. '/' .. tostring(why) return true end""")
        self.slot(2)
        self.assertEqual(self.g.X4LAN_RESYNC_UI.start(), (False, 'host_only'))
        self.slot(1)
        self.assertFalse(self.g.X4LAN_RESYNC_UI.state().flagged)
        self.assertTrue(self.g.X4LAN_RESYNC_UI.start())
        self.assertTrue(self.g.X4LAN_RESYNC_UI.state().running)     # the press counts as under way
        self.assertEqual(self.g.X4LAN_RESYNC_UI.start(), (False, 'running'))
        self.assertEqual(list(self.g.saves.values()), ['1830@1830/resync'])
        self.assertEqual([r for r in self.g.requests.values() if 'LOBBY REQUEST RESYNC' in str(r)], ['[X4LAN] LOBBY REQUEST RESYNC'])
        rows = list(self.g.logs.values())
        self.assertTrue(any(r.startswith('RESYNC_PRESSED slot=1 insync=true ') for r in rows), rows[-5:])
        self.assertTrue(any(r.startswith('RESYNC_IGNORED slot=1 why=running') for r in rows), rows[-5:])
        self.lua.execute("sync_text = sync_text .. '|ee:5e5c:1'")
        self.g.mp_menu.resync_watch(1, 1840)                       # the launcher's word: the others' notice as today
        self.assertIn('Resync: the game is saved and restarted for everyone, about 4 minutes.', self.chat()[-1])
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=1300|7|120|1|1:aa,2:bb||-|-'")
        self.g.mp_menu.resync_watch(1, 1900)
        self.assertEqual(self.chat()[-1], 'The restart was called off: the game goes on.')

    def test_an_x4ls_play_game_names_the_chats_resync_and_waiting_for_the_host(self):
        """10 Dec, the owner after a hand-test desync (an x4ls play launch): no Resync button was found. That game has no
        session page with a Resync button (no installed app behind it): the notice names what exists, the chat's /resync,
        which x4ls play acts on (native_gate_play_resync); the others wait for the host. The page's text form says so too."""
        for k, is_host in ((1, True), (2, False)):
            with self.subTest(slot=k):
                self.setUp()
                self.lua.execute('cfg.lobby = nil; cfg.native_gate_play_resync = true; X4LAN_SYNCVIEW = {out_first = 8362}')
                self.slot(k)
                self.assertTrue(self.watch(50, 8384))
                text = self.chat()[-1]
                self.assertNotIn('Multiplayer session', text)
                if is_host:
                    self.assertIn('You are the host: to resync, type /resync in the chat: the / key, then Enter.', text)
                else:
                    self.assertIn('Waiting for the host to resync.', text)
                self.assertIn('X4 closes and comes back by itself', text)
                line = self.g.mp_menu.page_line(5)
                self.assertEqual(line, 'OUT OF SYNC since step 8362: to resync, type /resync in the chat: the / key, then Enter'
                                 if is_host else 'OUT OF SYNC since step 8362: waiting for the host to resync')

    def test_a_game_nothing_resyncs_says_so_and_the_press_sends_nothing(self):
        """A launch whose launcher does not act on the host's request (no installed app, not x4ls play's resync): the notice
        does not offer a resync it cannot make, and the host's press asks no save and sends no request."""
        self.lua.execute('cfg.lobby = nil; X4LAN_SYNCVIEW = {out_first = 120}')
        self.slot(1)
        self.assertTrue(self.watch(50, 121))
        text = self.chat()[-1]
        self.assertIn('This game cannot be resynced from inside it: stop it and continue its desync save.', text)
        self.assertNotIn('/resync', text)
        self.lua.execute("saves = {}; ticklog.desync_save = function(step, tick) saves[#saves + 1] = step return true end")
        self.assertEqual(self.g.X4LAN_RESYNC_UI.start(), (False, 'no_resync'))
        self.assertEqual(len(self.g.saves), 0)
        self.assertFalse(any('LOBBY REQUEST RESYNC' in str(r) for r in self.g.requests.values()))
        self.lua.execute('X4LAN_CHAT.started = false; cfg.native_gate_play_resync = true')   # x4ls play without the chat: no way either
        self.assertIsNone(self.g.mp_menu.resync_how())

    def test_a_restart_under_way_says_its_own_and_a_called_off_one_tells_at_once(self):
        self.lua.execute('X4LAN_SYNCVIEW = {out_first = 120}')
        self.lua.execute("sync_text = sync_text .. '|ee:5e5c:1'")
        self.g.mp_menu.resync_watch(2, 160)                        # the host's launcher saves the game to restart it
        self.assertFalse(self.watch(100, 160))
        self.assertFalse(self.watch(400, 2000))                    # its save takes long: still no out-of-sync line
        self.assertTrue(all('OUT OF SYNC' not in t for t in self.chat()))
        self.lua.execute("sync_text = 'age_ms=10 count=1 refused=0 view=1300|7|120|1|1:aa,2:bb||-|-'")
        self.g.mp_menu.resync_watch(2, 2100)                       # called off ('1' gone): told at once
        self.assertTrue(self.watch(401, 2100))
        self.assertIn('OUT OF SYNC since step 120', self.chat()[-1])

    def test_the_session_watch_runs_it_on_every_client(self):
        self.lua.execute('X4LAN_SYNCVIEW = {out_first = 120}')
        self.lua.execute('clock = 100')
        self.g.mp_menu.session_watch()                             # the first frame that knows of the split
        self.assertTrue(any(r.startswith('OOS_NOTICE first=120 count=1 ') for r in self.g.logs.values()),
                        list(self.g.logs.values())[-10:])


if __name__ == '__main__':
    unittest.main()
