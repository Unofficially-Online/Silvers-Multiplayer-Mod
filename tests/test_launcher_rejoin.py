"""The restart after a desync (src/lockstep/launcher/rejoin.py; docs/NETPLAY.md "Restart after a desync"): synthetic
tests of the launcher's part (no X4, no relay process)."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import lobby, netplay, rejoin, savedgames  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
from master_support import RELEASE, MasterCase  # noqa: E402


def desync_save(run_dir, tick=4321, players=2, names=None):
    """A collected desync save as saves.Collector leaves it (RUN/saves/player/desync-t<T>.xml.gz and its sidecar)."""
    folder = Path(run_dir) / 'saves' / 'player'
    folder.mkdir(parents=True, exist_ok=True)
    (folder / f'desync-t{tick}.xml.gz').write_bytes(b'save')
    sidecar = {'format': savedgames.SIDECAR_FORMAT, 'kind': 'player', 'sha256': 'ab' * 32, 'file': f'desync-t{tick}.xml.gz',
               'session': {'players': players, 'mode': 'coop', 'base_start': 'x4ep1_gamestart_tutorial1'}, 'recipe': {},
               'slots': {}, 'names': names or {'1': 'Ana', '2': 'Tobi'}, 'tick': tick, 'save_name': 'desync',
               'game': {'id': 'g1', 'name': 'Friday', 'slot': 1}, 'collected': '2026-12-07 23:00:00'}
    (folder / f'desync-t{tick}.json').write_text(json.dumps(sidecar), encoding='utf-8')
    return folder


class Clock:
    def __init__(self, now=1000.0):
        self.now = now

    def __call__(self):
        return self.now


class WhereTests(unittest.TestCase):
    def test_where_word_round_trip_in_the_sync_views_characters(self):
        word = rejoin.where_word('K7QX3FNA', 47861, ['10.20.0.5', '127.0.0.1', '192.168.1.40', 'nope'])
        self.assertTrue(word.startswith('2:'))
        self.assertRegex(word, r'^[0-9a-f:,-]+$')            # what the gate's sync view takes (lockstep_sync_view.h)
        self.assertRegex(word, r'^(0|1|2(?::[0-9a-f,-]{0,110}){0,3})$')   # the relay's RESYNC_WORD
        self.assertEqual(rejoin.parse_where(word[2:]), {'code': 'K7QX3FNA', 'port': 47861,
                                                        'addresses': ['10.20.0.5', '192.168.1.40']})
        self.assertEqual(rejoin.where_word(), '2:-:-:-')
        self.assertEqual(rejoin.parse_where('-:-:-'), {'code': '', 'port': 0, 'addresses': []})
        self.assertEqual(rejoin.parse_where('zz:12:'), {'code': '', 'port': 18, 'addresses': []})


AUTO = {rejoin.SWITCH: '1'}   # the automatic restart of 0.26.4, opt-in since 9 Dec


class GuardTests(unittest.TestCase):
    def test_manual_by_default_and_the_hosts_resync_always_without_any_guard(self):
        """9 Dec, the owner: restarts only when the host presses a button. No switch (or anything but '1'): no split
        restarts the game; the host's press does, whatever the loop guard says."""
        for environ in ({}, {rejoin.SWITCH: '0'}, {rejoin.SWITCH: 'yes'}, {rejoin.RECENT_SWITCH: '60'}):
            self.assertFalse(rejoin.auto_mode(environ))
            self.assertEqual(rejoin.allowed(1000, 994, environ=environ, history=[]), (False, 'manual'))
        self.assertTrue(rejoin.auto_mode({rejoin.SWITCH: '1'}))
        self.assertTrue(rejoin.auto_mode({rejoin.RIG_SWITCH: '1'}))   # rigs: laptop_run passes X4LS_ only
        for history in ([], [1000 - 30], [900, 950, 990]):            # just restarted, three times in 30 minutes
            self.assertEqual(rejoin.allowed(1000, 990, manual=True, environ={}, history=history), (True, ''))
            self.assertEqual(rejoin.allowed(1000, 990, manual=True, environ=AUTO, history=history), (True, ''))

    def test_automatic_mode_not_soon_after_a_restart_not_too_often(self):
        history = []
        # a game that splits at once is restarted (9 Dec: the game-age guard left a split game running in silence)
        self.assertEqual(rejoin.allowed(1000, 994, environ=AUTO, history=history), (True, ''))
        self.assertEqual(rejoin.allowed(1000, 800, environ=AUTO, history=history), (True, ''))
        history[:] = [1000 - 240]   # restarted 4 minutes ago: a split again now is a loop
        self.assertEqual(rejoin.allowed(1000, 994, environ=AUTO, history=history), (False, 'recent'))
        self.assertEqual(rejoin.allowed(1000, 994, environ={**AUTO, rejoin.RECENT_SWITCH: '60'}, history=history), (True, ''))
        self.assertEqual(rejoin.allowed(760 + rejoin.RECENT_S + 1, 994, environ=AUTO, history=history), (True, ''))
        history[:] = [100, 300]
        self.assertEqual(rejoin.allowed(1000, 800, environ=AUTO, history=history), (False, 'often'))
        self.assertEqual(rejoin.allowed(100 + rejoin.WINDOW_S + 1, 800, environ=AUTO, history=history), (True, ''))


class HostWatchTests(unittest.TestCase):
    """The opt-in automatic mode (X4MP_AUTO_RESTART=1): the 0.26.4 restart at the split, unchanged."""
    ENV = AUTO

    def setUp(self):
        env = mock.patch.dict(os.environ)   # restored as it was after the test
        env.start()
        self.addCleanup(env.stop)
        for name in (rejoin.SWITCH, rejoin.RIG_SWITCH):
            os.environ.pop(name, None)
        os.environ.update(self.ENV)
        self.saved_history = list(rejoin.HISTORY)
        rejoin.HISTORY[:] = []
        self.tmp = tempfile.TemporaryDirectory()
        self.run = Path(self.tmp.name) / 'run'
        self.run.mkdir()
        self.words, self.shown, self.lines = [], [], []
        self.clock = Clock()

    def tearDown(self):
        rejoin.HISTORY[:] = self.saved_history
        self.tmp.cleanup()

    def watch(self, own_relay=True, tell=True):
        def told(word):
            self.words.append(word)
            return True
        return rejoin.Watch('host', self.run, self.clock() - 600, self.lines.append, tell=told if tell else None,
                            where=lambda: rejoin.where_word('', 47861, ['10.20.0.5']), show=self.shown.append,
                            own_relay=own_relay, clock=self.clock)

    def test_desync_save_end_continue(self):
        w = self.watch()
        w.poll()
        self.assertEqual(self.words, [])                                    # in sync: nothing
        w.client_line(1, '[X4LAN] NATIVE_GATE SYNCVIEW_OUT first=4300 compared=4310 mismatches=3 diverged=true')
        w.poll()
        self.assertEqual(self.words, ['1'])                                 # every page: saved and restarted
        self.assertEqual(self.shown[-1]['phase'], 'saving')
        self.clock.now += 5
        w.poll()
        self.assertEqual(self.words, ['1'])                                 # the save is not collected yet
        desync_save(self.run, tick=4321)
        w.poll()
        self.assertEqual(self.words, ['1', '2:-:baf5:0a140005'])
        self.assertFalse(w.over())
        w.client_line(1, '[X4LAN] NATIVE_GATE RESYNC_END_SEEN slot=1 where=-:baf5:0a140005 at=4400')
        w.poll()
        self.assertFalse(w.over())                                          # its relay still serves the others
        w.relay_line('NATIVE_GATE RESYNC_END tick=4400 after_s=3 why=left at=2026-12-07T23:00:00Z')
        w.poll()
        self.assertTrue(w.over())
        r = w.result()
        self.assertEqual((r['role'], r['desync'], r['tick']), ('host', 4300, 4321))
        self.assertEqual(r['save_id'], 'ab' * 8)
        self.assertEqual(len(rejoin.HISTORY), 1)
        info = {'public': True, 'name': 'Friday', 'slot': 2}
        self.assertEqual(rejoin.next_round({'rejoin': r}, info), f"CONTINUE|1|{'ab' * 8}|Friday|slot=2")
        self.assertEqual(netplay.parse_request(rejoin.next_round({'rejoin': r}, info)).slot, 2)

    def test_no_desync_save_in_a_minute_restarts_from_the_newest_earlier_save(self):
        """9 Dec: X4 refused the desync save for 133 s (a story's comm video, line after line). After SAVE_FALLBACK_S the
        restart continues the newest other save of the run (here a milestone at 3600 over an autosave at 1800), the page
        says so; a desync save collected before that wins."""
        for name, tick, kind in (('autosave-t1800', 1800, 'periodic'), ('terran-M5', 3600, 'milestone')):
            folder = desync_save(self.run, tick=tick)
            (folder / f'desync-t{tick}.xml.gz').rename(folder.parent / 'player' / f'{name}.xml.gz')
            data = json.loads((folder / f'desync-t{tick}.json').read_text(encoding='utf-8'))
            (folder / f'desync-t{tick}.json').unlink()
            data.update(kind=kind, file=f'{name}.xml.gz', save_name=name, title=name)
            (folder / f'{name}.json').write_text(json.dumps(data), encoding='utf-8')
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=5051')
        w.poll()
        self.clock.now += rejoin.SAVE_FALLBACK_S - 1
        w.poll()
        self.assertEqual(self.words, ['1'])                                 # still waiting for the desync save
        self.clock.now += 2
        w.poll()
        self.assertEqual(self.words, ['1', '2:-:baf5:0a140005'])
        self.assertTrue(any('restarts for everyone from the last save (terran-M5, step 3600)' in s['text'] for s in self.shown))
        self.assertTrue(any('newest earlier save terran-M5.xml.gz (tick 3600)' in line for line in self.lines))
        self.assertEqual(w.result()['tick'], 3600)
        # a desync save that comes in time is the one continued
        self.words.clear()
        rejoin.HISTORY[:] = []
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=5051')
        w.poll()
        desync_save(self.run, tick=5100)
        self.clock.now += rejoin.SAVE_FALLBACK_S + 1
        w.poll()
        self.assertEqual(w.result()['tick'], 5100)

    def test_the_save_not_made_in_time_cancel_and_no_relay_keep_the_game(self):
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=10')
        w.poll()
        self.clock.now += rejoin.SAVE_WAIT_S + 1
        w.poll()
        self.assertEqual(self.words, ['1', '0'])
        self.assertEqual((w.phase, self.shown[-1]['phase']), ('failed', 'failed'))
        self.assertIn('Press Resync, or stop the game and host it again with Continue from', self.shown[-1]['text'])
        w.request(True)                                                     # the host's Resync tries again
        w.poll()
        self.assertEqual(self.words[-1], '1')
        w.request(False)                                                    # ... and its Cancel
        w.poll()
        self.assertEqual((self.words[-1], w.phase), ('0', 'cancelled'))
        self.assertFalse(w.over())
        # the master's relay before this release: nobody to tell, no restart, the game goes on
        self.words.clear()
        w = self.watch(tell=False)
        w.client_line(1, 'SYNCVIEW_OUT first=10')
        w.poll()
        self.assertEqual((w.phase, w.why), ('off', 'master'))
        # the first seconds of a fresh game: restarted all the same
        w = rejoin.Watch('host', self.run, self.clock() - 30, self.lines.append, tell=lambda word: True, clock=self.clock)
        w.relay_line('NATIVE_GATE DESYNC tick=40 slot=2 first=33 digests=1:aa,2:bb')
        w.poll()
        self.assertEqual((w.desync, w.phase), (33, 'saving'))

    def test_a_split_soon_after_a_restart_names_the_newest_save_from_before_a_split(self):
        """9 Dec: the continued game split at step 120, 4 minutes after its restart; nothing restarted it and the page
        named no way out. Now: no restart (a loop), and the page names the newest save of the game made in sync."""
        runs = self.run.parent
        def save(run, kind, name, tick, collected, sha):
            folder = runs / run / 'saves' / ('milestones' if kind == 'milestone' else 'player')
            folder.mkdir(parents=True, exist_ok=True)
            (folder / f'{name}.xml.gz').write_bytes(b'save')
            (folder / f'{name}.json').write_text(json.dumps({
                'format': savedgames.SIDECAR_FORMAT, 'kind': kind, 'sha256': sha * 32, 'file': f'{name}.xml.gz',
                'session': {'players': 2, 'mode': 'coop', 'base_start': 'x4ep1_gamestart_tutorial1'}, 'recipe': {},
                'slots': {}, 'names': {}, 'tick': tick, 'save_name': name.split('-t')[0], 'title': 'The patrol',
                'game': {'id': '9a' * 8, 'name': 'Friday', 'slot': 1}, 'collected': collected}), encoding='utf-8')
        # the game before: split at 5051 (its relay's status), a milestone at 3906 and its desync save at 7882
        save('a', 'milestone', 'story-M5-slot1', 3906, '2026-12-07 22:00:00', 'cd')
        save('a', 'player', 'desync-t7882', 7882, '2026-12-07 22:10:00', 'ef')
        (runs / 'a' / 'desync-status.json').write_text(json.dumps({'first_mismatch': 5051}), encoding='utf-8')
        # this game (continued from desync-t7882): split at step 120, its launcher.log says so
        (self.run / 'launcher.log').write_text('15:27:40 netplay: the desync at step 120 was seen (relay)\n', encoding='utf-8')
        rejoin.HISTORY[:] = [self.clock() - 240]
        w = self.watch()
        w.client_line(1, '[X4LAN] NATIVE_GATE SYNCVIEW_OUT first=120 compared=143 mismatches=20 diverged=false')
        w.poll()
        self.assertEqual((w.phase, w.why, self.words), ('off', 'recent', []))
        self.assertIn('Out of sync since step 120', self.shown[-1]['text'])
        self.assertEqual(self.shown[-1]['phase'], 'flagged')
        save(self.run.name, 'player', 'desync-t257', 257, '2026-12-07 22:20:00', '12')   # collected a few s later: named now
        self.clock.now += 8
        w.poll()
        text = self.shown[-1]['text']
        self.assertIn("Continue 'The patrol' (step 3906), the newest save from before the split", text)
        self.assertIn('Its desync save would split again', text)
        shown = len(self.shown)
        w.poll()
        self.assertEqual(len(self.shown), shown)   # said once; the page keeps it
        self.assertEqual(savedgames.run_first_desync(self.run), 120)
        self.assertEqual(savedgames.run_first_desync(runs / 'a'), 5051)
        self.assertIsNone(savedgames.run_first_desync(runs / 'none'))


class ManualWatchTests(HostWatchTests):
    """The default (9 Dec, the owner's choice): a split restarts nothing; the host's Resync does, at once, with a save
    made after the press; a joiner's press does nothing."""
    ENV = {}
    test_desync_save_end_continue = None
    test_no_desync_save_in_a_minute_restarts_from_the_newest_earlier_save = None
    test_the_save_not_made_in_time_cancel_and_no_relay_keep_the_game = None
    test_a_split_soon_after_a_restart_names_the_newest_save_from_before_a_split = None

    def test_a_split_restarts_nothing_the_page_says_press_resync(self):
        w = self.watch()
        w.client_line(1, '[X4LAN] NATIVE_GATE SYNCVIEW_OUT first=4300 compared=4310 mismatches=3 diverged=true')
        w.relay_line('NATIVE_GATE DESYNC tick=4301 slot=2 first=4300 digests=1:aa,2:bb')
        for _ in range(3):
            w.poll()
            self.clock.now += rejoin.SAVE_WAIT_S
        self.assertEqual(self.words, [])                                    # nothing told the relay: no '1', no end
        self.assertEqual((w.phase, w.why, w.over()), ('off', 'manual', False))
        self.assertEqual(self.shown[-1]['phase'], 'flagged')
        text = self.shown[-1]['text']
        self.assertIn('Out of sync since step 4300', text)
        self.assertIn('Nothing restarts by itself: press Resync when you are ready', text)
        self.assertIn('saved and restarted for everyone, about 4 minutes', text)
        desync_save(self.run, tick=4321)                                    # the split's save comes: still nothing
        w.poll()
        self.assertEqual((self.words, w.phase), ([], 'off'))

    def test_the_hosts_press_restarts_from_a_save_made_after_it(self):
        rejoin.HISTORY[:] = [self.clock() - 30, self.clock() - 60]          # the loop guard would refuse an automatic one
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=4300')
        w.poll()
        desync_save(self.run, tick=4321)                                    # the split's save
        self.clock.now += 600                                               # ten minutes of play out of sync
        w.request(True)                                                     # the host presses Resync
        w.poll()
        self.assertEqual(self.words, ['1'])
        self.assertEqual(self.shown[-1]['phase'], 'saving')
        self.assertIn('about 4 minutes', self.shown[-1]['text'])
        self.clock.now += rejoin.SAVE_FALLBACK_S + 5
        w.poll()
        self.assertEqual(self.words, ['1'])                                 # not the split's save; no fall-back by itself
        desync_save(self.run, tick=40321)                                   # the save the press asked
        w.poll()
        self.assertEqual(self.words, ['1', '2:-:baf5:0a140005'])
        w.client_line(1, '[X4LAN] NATIVE_GATE RESYNC_END_SEEN slot=1 where=-:baf5:0a140005 at=40400')
        w.relay_line('NATIVE_GATE RESYNC_END tick=40400 after_s=3 why=left at=2026-12-09T16:00:00Z')
        w.poll()
        self.assertTrue(w.over())
        r = w.result()
        self.assertEqual((r['manual'], r['desync'], r['tick']), (True, 4300, 40321))
        self.assertEqual(rejoin.next_round({'rejoin': r}, {'name': 'Friday', 'slot': 1}), f"CONTINUE|0|{'ab' * 8}|Friday|slot=1")

    def test_a_press_without_a_save_in_time_keeps_the_game_and_may_be_pressed_again(self):
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=10')
        w.poll()
        w.request(True)
        w.poll()
        self.clock.now += rejoin.SAVE_WAIT_S + 1
        w.poll()
        self.assertEqual((self.words, w.phase), (['1', '0'], 'failed'))
        self.assertIn('Press Resync', self.shown[-1]['text'])
        w.request(True)
        w.poll()
        self.assertEqual((self.words[-1], w.phase), ('1', 'saving'))
        w.request(False)                                                    # the host's Cancel
        w.poll()
        self.assertEqual((self.words[-1], w.phase), ('0', 'cancelled'))

    def test_a_press_without_a_save_in_a_minute_offers_the_earlier_save_to_the_host(self):
        """After the host's press nothing falls back to an earlier save by itself (9 Dec): after SAVE_FALLBACK_S the page
        offers the newest earlier save (here the split's own desync save, newer than the autosave) and the host's chat
        hears of it once; the restart waits until the host takes it (RESYNC|offer)."""
        folder = desync_save(self.run, tick=1800)
        (folder / 'desync-t1800.xml.gz').rename(folder / 'autosave-t1800.xml.gz')
        data = json.loads((folder / 'desync-t1800.json').read_text(encoding='utf-8'))
        (folder / 'desync-t1800.json').unlink()
        data.update(kind='periodic', file='autosave-t1800.xml.gz', save_name='autosave', title='autosave-t1800')
        (folder / 'autosave-t1800.json').write_text(json.dumps(data), encoding='utf-8')
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=4300')
        w.poll()
        desync_save(self.run, tick=4321)                                    # the split's save
        self.assertFalse(w.take_offer())                                    # nothing offered: nothing taken
        w.request(True)
        w.poll()
        self.clock.now += rejoin.SAVE_FALLBACK_S + 1
        w.poll()
        self.assertEqual(self.words, ['1'])                                 # offered, not taken
        shown = self.shown[-1]
        self.assertEqual((shown['phase'], shown['running'], shown['offer']['tick']), ('saving', True, 4321))
        self.assertIn("press 'Restart from that save'", shown['text'])
        self.assertIn('/resync earlier', shown['news'])
        for _ in range(3):
            self.clock.now += 10
            w.poll()
        self.assertEqual(self.words, ['1'])
        self.assertTrue(w.take_offer())                                     # the host takes it
        self.assertFalse(w.take_offer())
        w.poll()
        self.assertEqual(self.words, ['1', '2:-:baf5:0a140005'])
        self.assertEqual(w.result()['tick'], 4321)

    def test_a_joiners_press_is_refused(self):
        w = rejoin.Watch('join', self.run, self.clock() - 600, self.lines.append, tell=lambda word: self.words.append(word) or True,
                         show=self.shown.append, clock=self.clock)
        w.client_line(2, 'SYNCVIEW_OUT first=10')
        w.request(True)
        w.poll()
        self.assertEqual((self.words, w.phase, w.manual), ([], 'play', False))
        self.assertFalse(w.take_offer())


class JoinWatchTests(unittest.TestCase):
    def test_a_joiner_ends_with_the_session_and_joins_again(self):
        clock = Clock()
        shown = []
        with tempfile.TemporaryDirectory() as tmp:
            w = rejoin.Watch('join', tmp, clock() - 600, lambda text: None, show=shown.append, clock=clock)
            w.client_line(2, '[X4LAN] NATIVE_GATE RESYNC_WORD slot=2 word=1 at=4301')
            self.assertEqual(shown[-1]['phase'], 'saving')
            w.poll()
            self.assertFalse(w.over())
            where = rejoin.where_word('K7QX3FNA', 47861, ['10.20.0.5'])[2:]
            w.client_line(2, f'[X4LAN] NATIVE_GATE RESYNC_END_SEEN slot=2 where={where} at=4400')

            class Keeper:
                milestone_pending = ['its own desync save']

                def zipping(self):
                    return False
            keeper = Keeper()
            w.poll(keeper)
            self.assertFalse(w.over())                                      # its own save is still being collected
            keeper.milestone_pending = []
            w.poll(keeper)
            self.assertTrue(w.over())
            r = w.result()
        self.assertEqual(r['where'], {'code': 'K7QX3FNA', 'port': 47861, 'addresses': ['10.20.0.5']})
        # a LAN game: its invite (the host keeps the token); a direct master game: the host's address; relay: the code
        token = 'cd' * 16
        lan = rejoin.next_round({'rejoin': r}, {'mode': 'lan', 'token': token, 'address': '10.20.0.5', 'tcp_port': 47861})
        target = netplay.join_target(netplay.parse_request(lan).text)
        self.assertEqual((target.kind, target.addresses, target.token), ('invite', (('10.20.0.5', 47861),), token))
        direct = rejoin.next_round({'rejoin': r}, {'mode': 'direct', 'code': 'K7QX3FNA', 'address': '203.0.113.9'})
        self.assertEqual(direct, 'JOINCODE|203.0.113.9:47861,10.20.0.5:47861')
        self.assertEqual(rejoin.next_round({'rejoin': r}, {'mode': 'relay', 'code': 'OLDCODE1'}), 'JOINCODE|K7QX3FNA')
        self.assertIsNone(rejoin.next_round({'rejoin': {'role': 'join'}}, {'mode': 'relay'}))
        self.assertIsNone(rejoin.next_round({'outcome': 'played'}, {}))


class PlayResyncTests(unittest.TestCase):
    """10 Dec, the owner after a hand-test desync (an x4ls play launch): no Resync button was found. x4ls play now plays
    the host's launcher itself: the chat's /resync (the probe's request row in the host's X4 log) saves the game, ends the
    session through its own relay's control file, and the save is continued and played again (rejoin.play_*)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.run = Path(self.tmp.name) / 'run'
        self.run.mkdir()
        self.control = self.run / 'relay-control.txt'
        self.control.write_text('', encoding='ascii')
        self.clock = Clock()
        self.said = []
        rejoin.HISTORY[:] = []

    def tearDown(self):
        self.tmp.cleanup()
        rejoin.HISTORY[:] = []

    def words(self):
        return [line.split(' ', 1)[1] for line in self.control.read_text(encoding='ascii').splitlines()]

    def test_the_chats_resync_saves_ends_and_names_the_save_to_continue(self):
        w = rejoin.play_watch(self.run, self.control, 0, self.said.append, clock=self.clock)
        before = []
        hook = rejoin.play_hook(w, None, lambda k, line: before.append(k))
        hook(2, '[=ERROR=] 1.0 [X4LAN] NATIVE_GATE SYNCVIEW_OUT first=8362 compared=8370 mismatches=2 diverged=true')
        w.poll()
        desync_save(self.run, tick=8703)                                    # the split's own save
        w.poll()
        self.assertEqual((self.words(), w.phase, w.why), ([], 'off', 'manual'))   # nothing restarts by itself
        hook(1, '[=ERROR=] 9.1 [X4LAN] LOBBY REQUEST RESYNC')                 # the host's /resync
        w.poll()
        self.assertEqual(self.words(), ['1'])
        self.clock.now += 10
        w.poll()
        self.assertEqual(self.words(), ['1'])                                # the split's save is not this resync's
        desync_save(self.run, tick=9100)                                    # the save the press asked
        w.poll()
        self.assertEqual(self.words(), ['1', '2:-:-:-'])
        hook(1, '[X4LAN] NATIVE_GATE SESSION_ENDED slot=p1 cause=resync reason=0')
        relayed = []
        rejoin.play_relay_hook(w, relayed.append)('NATIVE_GATE RESYNC_END tick=9150 after_s=2 why=left at=x')
        w.poll()
        self.assertTrue(w.over())
        self.assertTrue(w.relay_over and relayed)
        self.assertEqual(before, [2, 1, 1])                                 # the hook before it hears every line
        made = []

        def prepare(o, log=None):
            made.append(o)
            return {'overlay': str(o.out / 'overlay'), 'save': str(o.out / 'session-save.xml.gz')}
        overlay, snapshot = rejoin.play_continue({'rejoin': w.result(), 'run_dir': str(self.run)}, 'C:/o/native/x4lan_gate_64.dll',
                                                 self.said.append, prepare=prepare)
        self.assertEqual((made[0].milestone.name, made[0].out, made[0].gate_dll.name),
                         ('desync-t9100.xml.gz', self.run / 'resync-t9100', 'x4lan_gate_64.dll'))
        self.assertEqual((overlay, snapshot), (self.run / 'resync-t9100/overlay', self.run / 'resync-t9100/session-save.xml.gz'))
        self.assertIsNone(rejoin.play_continue({'outcome': 'played'}, 'x.dll'))

    def test_cancel_and_the_earlier_save_from_the_hosts_client(self):
        w = rejoin.play_watch(self.run, self.control, 0, self.said.append, clock=self.clock)
        hook = rejoin.play_hook(w)
        hook(1, 'SYNCVIEW_OUT first=10')
        hook(1, '[X4LAN] LOBBY REQUEST RESYNC')
        w.poll()
        hook(1, '[X4LAN] LOBBY REQUEST RESYNC|cancel')
        w.poll()
        self.assertEqual((self.words(), w.phase), (['1', '0'], 'cancelled'))
        desync_save(self.run, tick=5)                                       # the split's save
        hook(1, '[X4LAN] LOBBY REQUEST RESYNC')                             # pressed again
        w.poll()
        self.assertEqual(w.phase, 'saving')
        self.clock.now += rejoin.SAVE_FALLBACK_S + 1
        w.poll()                                                            # no save of the press: the earlier one offered
        self.assertTrue(w.offer)
        hook(1, '[X4LAN] LOBBY REQUEST RESYNC|offer')
        w.poll()
        self.assertEqual(self.words()[-1], '2:-:-:-')
        self.assertEqual(w.saved['tick'], 5)

    def test_only_a_game_with_every_player_here_and_its_relays_control(self):
        from lockstep.launcher import session
        o = session.Options(clients=2, overlay=Path('o'), snapshot=Path('s.xml.gz'), ticks=10, play=True)
        self.assertFalse(session.play_resync(o))                           # not asked (x4ls session, triage)
        o.resync = True
        self.assertFalse(session.play_resync(o))                           # no control file (not an adaptive game)
        o.control_file = self.control
        self.assertTrue(session.play_resync(o))
        self.assertFalse(session.play_resync(o, remote=(2,)))
        self.assertFalse(session.play_resync(o, opened=(2,)))
        with mock.patch.dict(os.environ, {'X4LS_PLAY_RESYNC': '0'}):
            self.assertFalse(session.play_resync(o))
        self.assertTrue(session.PLAY_RESYNC_LINE.startswith('X4LAN_CONFIG.native_gate_play_resync = true'))


class SlotKeyTests(unittest.TestCase):
    def test_a_nameless_player_gets_its_old_slot_back(self):
        from lockstep.launcher import nethost
        job = nethost.HostJob.__new__(nethost.HostJob)
        job.saved = {'players': 4, 'names': {1: 'Ana', 3: 'Kim'}}
        job.host_slot = 1

        class Flow:
            pass
        job.flow = Flow()
        job.flow.config = netplay.FlowConfig(kit=None, release='r', rejoin={'role': 'host'})
        keys = job.slot_keys()
        self.assertEqual(keys['3'], savedgames.name_key('Kim'))
        self.assertEqual((keys['2'], keys['4']), (rejoin.slot_key(2), rejoin.slot_key(4)))
        self.assertNotIn('1', keys)
        job.flow.config = netplay.FlowConfig(kit=None, release='r')     # not a restart: names only, as before
        self.assertEqual(sorted(job.slot_keys()), ['3'])
        flow = netplay.Flow.__new__(netplay.Flow)
        flow.backend = type('B', (), {'chat_name': lambda self: ''})()
        flow.config = netplay.FlowConfig(kit=None, release='r', rejoin={'role': 'join', 'slot': 4})
        self.assertEqual(flow.name_key(), rejoin.slot_key(4))
        flow.backend = type('B', (), {'chat_name': lambda self: 'Tobi'})()
        self.assertEqual(flow.name_key(), savedgames.name_key('Tobi'))


class RejoinThroughTheRealMaster(MasterCase):
    """The joiner's next round against the real master (src/lockstep/master on 127.0.0.1) and the real client: the old
    game ends after its host's '2' word, a lookup of its code finds nothing (or the old game) until the host registers
    the continued game with continues=, and then finds that one by the same code."""
    hook = False

    def test_the_joiner_waits_for_the_continued_game_by_the_old_code(self):
        from lockstep.launcher import masterclient, netjoin
        client = masterclient.MasterClient(f'http://127.0.0.1:{self.port}', timeout=10)
        old = client.create_game('Friday', False, RELEASE, 2, 'c' * 64, open_slots=(), want='auto')
        self.assertEqual(old.get('rejoin'), 1)
        client.resync(old['game_id'], old['secret'], '2:-:-:-')
        client.delete(old['game_id'], old['secret'])

        class Flow:
            net = netplay.Network()
            config = netplay.FlowConfig(kit=None, release=RELEASE, rejoin={'role': 'join', 'game_id': old['game_id'], 'slot': 2})
            log = staticmethod(lambda text: None)
        job = netjoin.JoinJob.__new__(netjoin.JoinJob)
        job.flow = Flow()
        shown, made = [], []
        job.show = lambda *lines, **fields: shown.append(lines)

        def sleep(seconds):   # the host prepares the continued game meanwhile
            if len(shown) == 2:
                made.append(client.create_game('Friday', False, RELEASE, 2, 'c' * 64, open_slots=(), want='auto',
                                               continues={'game_id': old['game_id'], 'secret': old['secret']}))
        job.sleep = sleep
        info = job.look_up(client, old['code'], None, None)
        self.assertEqual(made[0]['code'], old['code'])               # the continued game has the old code
        self.assertEqual(info['game_id'], made[0]['game_id'])
        self.assertTrue(any('Restarting after the desync' in line for lines in shown for line in lines))
        # a first round (no rejoin): an unknown code fails at once, as before
        Flow.config = netplay.FlowConfig(kit=None, release=RELEASE)
        with self.assertRaises(netplay.JobFailed):
            job.look_up(client, 'ZZZZ-ZZZZ', None, None)


def joiner_job(config, sleep=None):
    """A JoinJob without its flow's thread: master_join and look_up as the round after a Resync runs them."""
    import threading
    from lockstep.launcher import netjoin

    class Flow:
        net = netplay.Network()
        log = staticmethod(lambda text: None)
        name_key = staticmethod(lambda: '')
        chat_name = staticmethod(lambda: '')
    Flow.config = config
    job = netjoin.JoinJob.__new__(netjoin.JoinJob)
    job.flow = Flow()
    job.cancelled = threading.Event()
    job.shown = []
    job.show = lambda phase, *lines, **fields: job.shown.append(lines)
    job.sleep = sleep or (lambda seconds: None)
    return job


class UploadWaitThroughTheRealMaster(MasterCase):
    """Row 88 (9 Dec): after the host's Resync the joiner's automatic join found the continued game registered at the master
    before its session was uploaded, asked 5 times in 15 s and gave up ('The host has not uploaded its session yet'); a
    manual join a minute later worked. The join now waits for the upload (the page says so), on its own clock."""
    hook = False

    def test_the_join_waits_while_the_host_still_uploads_its_save(self):
        from lockstep.launcher import masterclient, netkit
        client = masterclient.MasterClient(f'http://127.0.0.1:{self.port}', timeout=10)
        old = client.create_game('Friday', False, RELEASE, 2, 'c' * 64, open_slots=(), want='auto')
        client.resync(old['game_id'], old['secret'], '2:-:-:-')
        client.delete(old['game_id'], old['secret'])
        new = client.create_game('Friday', False, RELEASE, 2, 'd' * 64, open_slots=(), want='auto',
                                 continues={'game_id': old['game_id'], 'secret': old['secret']})
        folder = Path(self.tmp.name) / 'upload'
        folder.mkdir()
        sleeps = []

        def sleep(seconds):   # the host's upload ends after a minute: 12 asks at 5 s (the old join gave up after 5)
            sleeps.append(seconds)
            if len(sleeps) == 12:
                for name in netkit.SESSION_FILES:
                    path = folder / name
                    path.write_bytes(b'{}' if name.endswith('.json') else b'continued save')
                    client.upload(new['game_id'], new['secret'], name, path)
        job = joiner_job(netplay.FlowConfig(kit=None, release=RELEASE, rejoin={'role': 'join', 'game_id': old['game_id'],
                                                                              'slot': 2, 'save_sha256': 'e' * 64}), sleep)
        joined = job.master_join(client, new['game_id'], old['code'])
        self.assertEqual(set(joined['files']), set(netkit.SESSION_FILES))
        self.assertEqual(len(sleeps), 12)
        self.assertTrue(all(seconds == 5 for seconds in sleeps))
        self.assertTrue(any("Waiting for the host's save" in line for lines in job.shown for line in lines), job.shown)
        players = [row['slot'] for row in client.lobby(new['game_id'], new['host_ticket'])['players']]
        self.assertEqual(sorted(players), [1, 2])   # each unanswered try left again: one place taken, the joiner's


class UploadWaitTests(unittest.TestCase):
    """The join's wait for the host's upload and the guarantee that the round after a restart never takes the round
    before's session (a fake master: the files it names per join)."""

    class Master:
        def __init__(self, answers):
            self.answers = list(answers)
            self.joins = self.leaves = 0

        def join(self, game_id, release, code=None, **extra):
            self.joins += 1
            files = self.answers.pop(0) if len(self.answers) > 1 else self.answers[0]
            return {'ticket': 'a' * 32, 'slot': 2, 'files': files}

        def leave(self, game_id, ticket, step=None):
            self.leaves += 1

    @staticmethod
    def files(save_sha):
        from lockstep.launcher import netkit
        return {name: {'size': 1, 'sha256': save_sha if name == netkit.SESSION_SAVE else 'f' * 64}
                for name in netkit.SESSION_FILES}

    def test_the_session_of_the_round_before_is_never_joined_again(self):
        config = netplay.FlowConfig(kit=None, release='r', rejoin={'role': 'join', 'game_id': 'old', 'slot': 2,
                                                                   'save_sha256': 'a' * 64})
        master = self.Master([self.files('a' * 64), self.files('a' * 64), self.files('b' * 64)])
        job = joiner_job(config)
        joined = job.master_join(master, 'new', 'K7QX-3FNA')
        self.assertEqual(master.joins, 3)
        from lockstep.launcher import netkit
        self.assertEqual(joined['files'][netkit.SESSION_SAVE]['sha256'], 'b' * 64)
        # a first join (no restart) takes whatever the host offers
        master = self.Master([self.files('a' * 64)])
        self.assertEqual(joiner_job(netplay.FlowConfig(kit=None, release='r')).master_join(master, 'g', 'K7QX-3FNA')['slot'], 2)

    def test_after_the_wait_the_page_says_so_with_try_again(self):
        from lockstep.launcher import netjoin
        master = self.Master([{}])
        with mock.patch.object(netjoin, 'UPLOAD_WAIT_S', 0):
            with self.assertRaises(netplay.JobFailed) as failed:
                joiner_job(netplay.FlowConfig(kit=None, release='r')).master_join(master, 'g', 'K7QX-3FNA')
        self.assertIn('did not arrive', failed.exception.lines[0])
        self.assertIn('Try again', failed.exception.lines[1])
        self.assertEqual((master.joins, master.leaves), (1, 1))

    def test_a_code_that_still_names_the_old_game_after_the_wait_is_not_joined(self):
        """look_up after REJOIN_WAIT_S: the code still names the game before the resync (the host never continued it, or
        too late): the join stops with a clear line instead of joining that game."""
        class Master:
            def code(self, code):
                return {'game_id': 'oldgame', 'name': 'Friday'}
        config = netplay.FlowConfig(kit=None, release='r', rejoin={'role': 'join', 'game_id': 'oldgame', 'slot': 2,
                                                                   'began': -1e9})
        with self.assertRaises(netplay.JobFailed) as failed:
            joiner_job(config).look_up(Master(), 'K7QX-3FNA', None, None)
        self.assertIn('did not open in time', failed.exception.lines[0])
        # a first round: the same answer is the game to join
        self.assertEqual(joiner_job(netplay.FlowConfig(kit=None, release='r')).look_up(Master(), 'K7QX-3FNA', None, None)
                         ['game_id'], 'oldgame')

    def test_the_round_keeps_the_session_save_it_played(self):
        from lockstep.launcher import netjoin, netkit
        job = netjoin.JoinJob.__new__(netjoin.JoinJob)
        start = netplay.SessionStart(slot=2, clients=2, relay_host='203.0.113.5', port=47200, token='a' * 32, arm_at=1,
                                     overlay=Path('o'), snapshot=Path('s'), mode='relay')
        files = netkit.SessionFiles(overlay=Path('o'), snapshot=Path('s'), recipe={}, players=2, sha256='c' * 64)
        info = job.rejoin_info(start, {'code': 'K7QX-3FNA', 'game_id': 'g1'}, files)
        self.assertEqual(info['save_sha256'], 'c' * 64)
        self.assertEqual(info['game_id'], 'g1')


class RigTailTests(unittest.TestCase):
    def test_a_rigs_script_goes_into_the_config_and_only_a_one_line_table(self):
        from lockstep.launcher import session
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'warp.lua'
            path.write_text("{{{300,'sector_warp',2,'cluster_01_sector001_macro',12000,2000,12000}},{}}", encoding='utf-8')
            self.assertEqual(session.test_script_tail(str(path)),
                             "X4LAN_CONFIG.native_gate_ui_replay_script = {{{300,'sector_warp',2,'cluster_01_sector001_macro',"
                             "12000,2000,12000}},{}}\n")
            path.write_text('os.exit()', encoding='utf-8')
            with self.assertRaises(SystemExit):
                session.test_script_tail(str(path))
        self.assertEqual(session.test_script_tail(''), '')


class KitSessionTests(unittest.TestCase):
    def test_a_joiner_plays_its_kits_session_only_when_the_host_offers_that_one(self):
        from lockstep.launcher import netjoin, netkit
        own = netkit.SessionFiles(overlay=Path('o'), snapshot=Path('s'), recipe={}, players=2, sha256='a' * 64)
        same = {'files': {netkit.SESSION_SAVE: {'sha256': 'a' * 64, 'size': 1}}}
        continued = {'files': {netkit.SESSION_SAVE: {'sha256': 'b' * 64, 'size': 1}}}
        self.assertTrue(netjoin.JoinJob.hosts_own(own, same))
        self.assertFalse(netjoin.JoinJob.hosts_own(own, continued))   # rj2a: the restart's continued game
        self.assertTrue(netjoin.JoinJob.hosts_own(own, {}))           # an older host offers no files


class NextRoundTests(unittest.TestCase):
    def test_the_lobby_starts_the_next_round_by_itself(self):
        """netlobby.run: a round that ended for the restart goes on with the next round's first request (the host's
        CONTINUE, auto start, 90 s, a shorter load wait; a joiner's JOINCODE), the rig's forced desync dropped; a round
        without it ends the lobby as before."""
        import os
        from unittest import mock
        from lockstep.launcher import netlobby
        token = 'cd' * 16
        rounds = [{'outcome': 'played', 'rejoin': {'role': 'host', 'save_id': 'ab' * 8},
                   'rejoin_info': {'role': 'host', 'mode': 'lan', 'public': False, 'name': 'Friday', 'slot': 1, 'token': token}},
                  {'outcome': 'played'}]
        seen = []

        def run_once(o, log):
            seen.append(o)
            return rounds[len(seen) - 1]
        o = lobby.LobbyOptions(request='HOST|0|2|Friday', load_wait=30)
        with mock.patch.object(netlobby, 'run_once', run_once),                 mock.patch.dict(os.environ, {'X4LS_TEST_DESYNC': '2:1500:world'}):
            netlobby.run(o, log=lambda text: None)
            self.assertNotIn('X4LS_TEST_DESYNC', os.environ)
        self.assertEqual(len(seen), 2)
        again = seen[1]
        self.assertEqual(again.request, f"CONTINUE|0|{'ab' * 8}|Friday|slot=1")
        self.assertEqual((again.auto_start, again.start_after, again.load_wait), (True, rejoin.START_AFTER_S, rejoin.LOAD_WAIT_S))
        self.assertEqual(again.rejoin['token'], token)


class RequestTests(unittest.TestCase):
    def test_resync_and_its_cancel(self):
        for text, on in (('RESYNC', True), ('RESYNC|cancel', False)):
            request = netplay.parse_request(text)
            self.assertEqual((request.kind, request.on), ('RESYNC', on))
            self.assertEqual(netplay.request_text(request), text)
        self.assertIsNone(netplay.parse_request('RESYNC|now'))
        request = netplay.parse_request('RESYNC|offer')   # the host's 'Restart from that save' (/resync earlier)
        self.assertEqual((request.kind, request.on, request.text), ('RESYNC', True, 'offer'))
        self.assertEqual(netplay.request_text(request), 'RESYNC|offer')

    def test_the_flow_hands_it_to_the_running_sessions_watch(self):
        got = []

        class W:
            def request(self, on):
                got.append(on)

            def take_offer(self):
                got.append('offer')
                return True
        flow = netplay.Flow.__new__(netplay.Flow)
        flow.session_info = {'rejoin_watch': W()}
        flow.log = lambda text: None
        flow.job = None
        flow.dispatch(netplay.parse_request('RESYNC'))
        flow.dispatch(netplay.parse_request('RESYNC|cancel'))
        flow.dispatch(netplay.parse_request('RESYNC|offer'))
        self.assertEqual(got, [True, False, 'offer'])


if __name__ == '__main__':
    unittest.main()
