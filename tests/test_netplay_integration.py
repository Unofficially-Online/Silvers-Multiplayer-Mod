"""Packages 1 and 2 together (docs/NETPLAY.md): the real master (src/lockstep/master) on 127.0.0.1 and the real client
(src/lockstep/launcher/masterclient.py, nat.py). The packages were written apart against the contract; each has its own
tests against a fake of the other, so this one checks that the two halves agree on the wire: a host makes a game,
uploads its session, a joiner finds it by code and in the list, downloads and checks the files, both are ready, the host
starts it, and the master hands out the relay it started."""
import hashlib
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from master_support import RELEASE, MasterCase, recipe  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from lockstep.launcher import masterclient, nat  # noqa: E402


class HostAndJoinThroughTheRealMaster(MasterCase):
    hook = False   # the client IP is the real one (127.0.0.1)

    def test_a_game_from_registration_to_the_relay(self):
        client = masterclient.MasterClient(f'http://127.0.0.1:{self.port}', timeout=10)
        self.assertTrue(client.health().get('version'))
        echo = client.echo_address()
        self.assertEqual(echo, ('127.0.0.1', self.master.echo_port))
        seen = nat.public_endpoint(*echo, timeout=2.0)
        self.assertIsNotNone(seen)
        self.assertEqual(seen[0], '127.0.0.1')

        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            save = tmp / 'session-save.xml.gz'
            save.write_bytes(b'not really a save' * 4096)
            session_json = tmp / 'session.json'
            session_json.write_text('{"format": "X4LAN_SESSION_1"}')
            recipe_json = tmp / 'play-recipe.json'
            recipe_json.write_bytes(recipe(players=2))
            sha = hashlib.sha256(save.read_bytes()).hexdigest()

            game = client.create_game('Integration', True, RELEASE, 2, sha, open_slots=(), want='relay')
            for key in ('game_id', 'code', 'secret', 'host_ticket'):
                self.assertTrue(game.get(key), key)
            for path in (save, session_json, recipe_json):
                stored = client.upload(game['game_id'], game['secret'], path.name, path)
                self.assertEqual(stored['sha256'], hashlib.sha256(path.read_bytes()).hexdigest())

            listed = [g for g in client.games(RELEASE) if g['game_id'] == game['game_id']]
            self.assertEqual(len(listed), 1)
            self.assertTrue(listed[0]['compatible'])
            typed = game['code'].replace('-', '').lower()   # as a player might type it
            self.assertEqual(nat.normalize_code(typed), game['code'])
            self.assertEqual(client.code(nat.normalize_code(typed))['game_id'], game['game_id'])

            joined = client.join(game['game_id'], RELEASE, code=game['code'])
            self.assertEqual(joined['slot'], 2)
            for name, info in joined['files'].items():
                got = client.download(game['game_id'], joined['ticket'], name, tmp / 'dl' / name, info['sha256'], info['size'])
                self.assertEqual(got.read_bytes(), (tmp / name).read_bytes())

            client.heartbeat(game['game_id'], joined['ticket'], tick=0, state='lobby')
            client.ready(game['game_id'], joined['ticket'])
            client.start(game['game_id'], game['secret'])
            end = time.time() + 30
            start = None
            since = 0
            while time.time() < end and not start:
                lobby = client.lobby(game['game_id'], joined['ticket'], since=since, wait=5)
                since = lobby.get('stamp', since)
                start = lobby.get('start')
            self.assertIsNotNone(start, 'the start never reached the joiner')
            self.assertEqual(start['mode'], 'relay')
            relay = start['relay']
            self.assertTrue(relay['port'] and relay['token'])
            self.assertGreater(start['load_at'], time.time())

            # the host removes player 2 in the game (item 17, 7 Dec): the master's relay hears it in its control file,
            # the removed player's poll says so (LobbyWatch.removed: "The host removed you from this game.")
            client.kick(game['game_id'], game['secret'], 2)
            control = self.master.games[game['game_id']].relay.run_dir / 'control.txt'
            self.assertEqual(control.read_text(encoding='ascii'), 'kick 2\n')
            with self.assertRaises(masterclient.MasterError) as removed:
                client.lobby(game['game_id'], joined['ticket'], wait=0)
            self.assertEqual((removed.exception.status, removed.exception.code), (403, 'removed'))
            # (this recipe's relay is protocol 4: the control file is read by protocol 5's relay, tested live)
            # after a desync the host restarts the game for everyone (rejoin, 0.26.3): its relay hears 'resync <info>';
            # only the host may ask
            self.assertEqual(game.get('rejoin'), 1)
            with self.assertRaises(masterclient.MasterError) as refused:
                client.resync(game['game_id'], joined['ticket'], '1f40:2')
            self.assertEqual(refused.exception.status, 403)
            client.resync(game['game_id'], game['secret'], '1f40:2')
            self.assertEqual(control.read_text(encoding='ascii'), 'kick 2\nresync 1f40:2\n')
            client.delete(game['game_id'], game['secret'])
            with self.assertRaises(masterclient.MasterError) as gone:
                client.code(game['code'])
            self.assertEqual(gone.exception.status, 404)
            # its restart continues it: the same code (create_game's continues; a 0.26.2 client sends none)
            again = client.create_game('Integration', True, RELEASE, 2, sha, want='relay',
                                       continues={'game_id': game['game_id'], 'secret': game['secret']})
            self.assertEqual((again['code'], again['rejoin']), (game['code'], 1))
            self.assertEqual(client.code(game['code'])['game_id'], again['game_id'])
            with self.assertRaises(masterclient.MasterError) as wrong:
                client.create_game('Integration', True, RELEASE, 2, sha, want='relay',
                                   continues={'game_id': game['game_id'], 'secret': again['secret']})
            self.assertEqual((wrong.exception.status, wrong.exception.code), (403, 'forbidden'))

    def test_a_drop_in_join_from_the_saver_through_the_master_to_the_joiner(self):
        """The host plays alone with one drop-in slot; a joiner takes it while the game runs; the relay (a stand-in log)
        has the host save the join; netdropin.JoinSender sends the files with the real client (the package compressed),
        the master unpacks and checks it, and the joiner fetches it from the relay's file service as hot_join does."""
        from lockstep.launcher import hotjoin, joinfiles, netdropin, netplay, serve
        from test_master_relay import FakeJoin
        original = hotjoin.join_tools
        hotjoin.join_tools = lambda: FakeJoin
        self.addCleanup(setattr, hotjoin, 'join_tools', original)
        client = masterclient.MasterClient(f'http://127.0.0.1:{self.port}', timeout=10)
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            recipe_json = tmp / 'play-recipe.json'
            recipe_json.write_bytes(recipe(players=2, open_slots=(2,)))
            game = client.create_game('Drop-in', True, RELEASE, 2, 'a' * 64, open_slots=(2,), want='relay')
            client.upload(game['game_id'], game['secret'], recipe_json.name, recipe_json)
            client.start(game['game_id'], game['secret'])       # the host is the whole common load
            listed = [g for g in client.games(RELEASE) if g['game_id'] == game['game_id']][0]
            self.assertEqual((listed['state'], listed['open_slots_free']), ('started', 1))
            joined = client.join(game['game_id'], RELEASE, code=game['code'])
            self.assertEqual(joined['slot'], 2)
            start = client.lobby(game['game_id'], joined['ticket'], wait=0)['start']
            save = tmp / 'profile' / 'mpjoin' / 'j900.xml.gz'
            package = save.with_name('j900.x4join')
            save.parent.mkdir(parents=True)
            save.write_bytes(b'the join save')
            package.write_bytes(f'save={hashlib.sha256(save.read_bytes()).hexdigest()}=900'.encode() + bytes(200_000))
            running = self.master.games[game['game_id']].relay
            stand_in = running.run_dir / 'stand-in-relay.log'
            running.dropin.relay_log = serve.RelayLog(stand_in)
            sha = hashlib.sha256(package.read_bytes()).hexdigest()
            stand_in.write_text(f'NATIVE_GATE JOIN slot=2 saved slot=1 tick=900 bytes=13 package={sha} portable={"f" * 32}\n'
                                f'NATIVE_GATE JOIN slot=2 ready saver=1 package={sha}\n')
            watch = netplay.LobbyWatch(client, game['game_id'], game['host_ticket'], (masterclient.MasterError, OSError), wait=2)
            logs = []
            sender = netdropin.JoinSender(client, game['game_id'], game['secret'], tmp / 'profile', watch,
                                          (masterclient.MasterError, OSError), log=logs.append)
            sender.start()
            try:
                target = tmp / 'joiner' / 'j900.x4join'
                target.parent.mkdir()
                how = joinfiles.fetch_package('127.0.0.1', start['relay']['port'], start['relay']['token'], 2, target.name,
                                              target, hashlib.sha256(package.read_bytes()).hexdigest(), offer_wait_s=30,
                                              log=logs.append)
                self.assertEqual(how, 'gz')
                self.assertEqual(target.read_bytes(), package.read_bytes())
                got = joinfiles.fetch('127.0.0.1', start['relay']['port'], start['relay']['token'], 2, save.name,
                                      target.with_name(save.name), retries=1, offer_wait_s=30)
                self.assertEqual(got, hashlib.sha256(save.read_bytes()).hexdigest())
                self.assertTrue(fakes_wait(lambda: 900 in sender.sent, 10), logs)
            finally:
                sender.stop()
                watch.stop()
            self.assertTrue(any('compressed to' in line for line in logs), logs)
            client.delete(game['game_id'], game['secret'])

    def test_a_drop_in_join_with_two_savers_gets_the_package_the_relay_chose(self):
        """v0.26.5 (10 Dec, live): players 1 and 2 play, player 3 drops in. Every present slot saves at T and the relay
        writes one SAVED row per saver, each naming that saver's own package (the bytes differ by saver), then the ready
        row of the one the joiner is told of (saver 1's, NGJOINSTATE). The master took the last SAVED row (saver 2's, the
        slower PC): the host's upload of package 1 was refused ('bad_sha256: the unpacked package is not the one the relay
        announced'), saver 2's launcher was asked and its package served, and the joiner refused it ('the unpacked
        package does not match the announced SHA-256'). The whole route: both savers' JoinSenders with the real client,
        the master's unpack and check, the joiner's fetch_package; packages of several MB (the 1 MiB chunks)."""
        import os
        from lockstep.launcher import hotjoin, joinfiles, netdropin, netplay, serve
        from test_master_relay import FakeJoin
        original = hotjoin.join_tools
        hotjoin.join_tools = lambda: FakeJoin
        self.addCleanup(setattr, hotjoin, 'join_tools', original)
        client = masterclient.MasterClient(f'http://127.0.0.1:{self.port}', timeout=30)
        errors = (masterclient.MasterError, OSError)
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            recipe_json = tmp / 'play-recipe.json'
            recipe_json.write_bytes(recipe(players=3, open_slots=(3,)))
            game = client.create_game('Drop-in 3', True, RELEASE, 3, 'a' * 64, open_slots=(3,), want='relay')
            client.upload(game['game_id'], game['secret'], recipe_json.name, recipe_json)
            second = client.join(game['game_id'], RELEASE, code=game['code'])   # player 2: present from the start
            self.assertEqual(second['slot'], 2)
            client.heartbeat(game['game_id'], second['ticket'], tick=0, state='lobby')
            client.ready(game['game_id'], second['ticket'])
            client.start(game['game_id'], game['secret'])
            third = client.join(game['game_id'], RELEASE, code=game['code'])    # player 3: drops in while it runs
            self.assertEqual(third['slot'], 3)
            start = client.lobby(game['game_id'], third['ticket'], wait=0)['start']
            shas = {}
            for saver in (1, 2):   # each saver's own join save and package of tick 900 (a package is mostly zeros)
                folder = tmp / f'profile{saver}' / 'mpjoin'
                folder.mkdir(parents=True)
                save = folder / 'j900.xml.gz'
                save.write_bytes(f'the join save of saver {saver}'.encode() * 1000)
                package = folder / 'j900.x4join'
                package.write_bytes(f'save={hashlib.sha256(save.read_bytes()).hexdigest()}=900'.encode()
                                    + bytes(3 << 20) + os.urandom(1 << 20) + bytes(3 << 20))
                shas[saver] = hashlib.sha256(package.read_bytes()).hexdigest()
            running = self.master.games[game['game_id']].relay
            stand_in = running.run_dir / 'stand-in-relay.log'
            running.dropin.relay_log = serve.RelayLog(stand_in)
            logs = {1: [], 2: []}
            watches = {1: netplay.LobbyWatch(client, game['game_id'], game['host_ticket'], errors, wait=2),
                       2: netplay.LobbyWatch(client, game['game_id'], second['ticket'], errors, wait=2)}
            senders = {1: netdropin.JoinSender(client, game['game_id'], game['secret'], tmp / 'profile1', watches[1], errors,
                                               log=logs[1].append),
                       2: netdropin.JoinSender(client, game['game_id'], second['ticket'], tmp / 'profile2', watches[2], errors,
                                               log=logs[2].append)}
            for sender in senders.values():
                sender.start()
            try:
                # the relay's rows in the live order: saver 1 first, saver 2 (the slower PC) later, then ready; live, saver 2's
                # row came while the host still uploaded (its 32 MB took seconds), here all three are read in one poll
                with stand_in.open('a') as f:
                    f.write(f'NATIVE_GATE JOIN slot=3 saved slot=1 tick=900 bytes=13 package={shas[1]} portable={"f" * 32} at=905\n'
                            f'NATIVE_GATE JOIN slot=3 saved slot=2 tick=900 bytes=13 package={shas[2]} portable={"f" * 32} at=930\n'
                            f'NATIVE_GATE JOIN slot=3 ready saver=1 package={shas[1]}\n')
                target = tmp / 'joiner' / 'j900.x4join'
                target.parent.mkdir()
                joiner_logs = []
                how = joinfiles.fetch_package('127.0.0.1', start['relay']['port'], start['relay']['token'], 3, target.name,
                                              target, shas[1], offer_wait_s=60, log=joiner_logs.append)   # NGJOINSTATE's
                self.assertEqual(how, 'gz')
                self.assertEqual(hashlib.sha256(target.read_bytes()).hexdigest(), shas[1])
                self.assertTrue(fakes_wait(lambda: 900 in senders[1].sent, 30), logs)
            finally:
                for sender in senders.values():
                    sender.stop()
                for watch in watches.values():
                    watch.stop()
            self.assertFalse([line for line in logs[1] if 'not sent' in line], logs[1])
            self.assertEqual((senders[2].tries, logs[2]), ({}, []))   # the other saver is never asked for its files
            client.delete(game['game_id'], game['secret'])


def fakes_wait(predicate, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if predicate():
            return True
        time.sleep(0.05)
    return predicate()


if __name__ == '__main__':
    unittest.main()
