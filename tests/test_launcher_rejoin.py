"""The restart after a desync (src/lockstep/launcher/rejoin.py; docs/NETPLAY.md "Restart after a desync"): synthetic
tests of the launcher's part (no X4, no relay process)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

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


class GuardTests(unittest.TestCase):
    def test_not_at_the_start_not_too_often_not_when_off_and_the_hosts_resync_always(self):
        history = []
        self.assertEqual(rejoin.allowed(1000, 950, environ={}, history=history), (False, 'first'))
        self.assertEqual(rejoin.allowed(1000, 800, environ={}, history=history), (True, ''))
        self.assertEqual(rejoin.allowed(1000, 990, environ={rejoin.FIRST_SWITCH: '5'}, history=history), (True, ''))
        self.assertEqual(rejoin.allowed(1000, 800, environ={rejoin.SWITCH: '0'}, history=history), (False, 'off'))
        history[:] = [100, 900]
        self.assertEqual(rejoin.allowed(1000, 800, environ={}, history=history), (False, 'often'))
        self.assertEqual(rejoin.allowed(100 + rejoin.WINDOW_S + 1, 800, environ={}, history=history), (True, ''))
        self.assertEqual(rejoin.allowed(1000, 990, manual=True, environ={rejoin.SWITCH: '0'}, history=history), (True, ''))


class HostWatchTests(unittest.TestCase):
    def setUp(self):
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

    def test_the_save_not_made_in_time_cancel_and_no_relay_keep_the_game(self):
        w = self.watch()
        w.client_line(1, 'SYNCVIEW_OUT first=10')
        w.poll()
        self.clock.now += rejoin.SAVE_WAIT_S + 1
        w.poll()
        self.assertEqual(self.words, ['1', '0'])
        self.assertEqual((w.phase, self.shown[-1]['phase']), ('failed', 'failed'))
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
        # the first two minutes of a session
        w = rejoin.Watch('host', self.run, self.clock() - 30, self.lines.append, tell=lambda word: True, clock=self.clock)
        w.relay_line('NATIVE_GATE DESYNC tick=40 slot=2 first=33 digests=1:aa,2:bb')
        w.poll()
        self.assertEqual((w.desync, w.phase, w.why), (33, 'off', 'first'))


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

    def test_the_flow_hands_it_to_the_running_sessions_watch(self):
        got = []

        class W:
            def request(self, on):
                got.append(on)
        flow = netplay.Flow.__new__(netplay.Flow)
        flow.session_info = {'rejoin_watch': W()}
        flow.log = lambda text: None
        flow.job = None
        flow.dispatch(netplay.parse_request('RESYNC'))
        flow.dispatch(netplay.parse_request('RESYNC|cancel'))
        self.assertEqual(got, [True, False])


if __name__ == '__main__':
    unittest.main()
