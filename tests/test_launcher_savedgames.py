"""Saved multiplayer games and their continue (src/lockstep/launcher/savedgames.py; saves.py's names and game, the
CONTINUE request, the slot match at the master and the LAN host, the stand-in of a missing player).
Synthetic: sidecars, log rows and lobby rows written here; no X4, no network."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import lobby, milestone, nethost, netlan, netplay, saves, savedgames, session  # noqa: E402
from lockstep.master import games as master_games  # noqa: E402


def write_save(runs, run, kind, name, tick, names=None, game=None, players=2, mode='coop', collected='2026-12-01 10:00:00',
               start='x4ep1_gamestart_discover', body=None, open_slots=()):
    """A save and its sidecar as saves.Collector writes them, in runs/<run>/saves[/player|/milestones]."""
    folder = Path(runs) / run / 'saves'
    if kind == 'player':
        folder = folder / 'player'
    elif kind == 'milestone':
        folder = folder / 'milestones'
    folder.mkdir(parents=True, exist_ok=True)
    body = body or f'{run} {name} {tick}'.encode()
    save = folder / f'{name}.xml.gz'
    save.write_bytes(body)
    data = {'format': saves.SIDECAR_FORMAT, 'kind': kind, 'name': name, 'tick': tick, 'file': save.name,
            'sha256': hashlib.sha256(body).hexdigest(), 'names': names or {}, 'collected': collected,
            'session': {'players': players, 'mode': mode, 'base_start': start}, 'recipe': {'open': list(open_slots)},
            'save_name': name.rsplit('-t', 1)[0] if kind == 'player' else None, 'title': 'Chapter 1' if kind == 'milestone' else None}
    if game is not None:
        data['game'] = game
    (folder / f'{name}.json').write_text(json.dumps(data))
    return save


class SavedGamesTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.runs = Path(self.dir.name) / 'runs'

    def test_a_game_is_its_line_of_saves_newest_first_with_its_players_names(self):
        game = {'id': 'a' * 16, 'name': 'Friday coop', 'played_ticks': 108000, 'tick_hz': 30}
        write_save(self.runs, 'r1', 'periodic', 'c1-t18000', 18000, {'1': 'Ana', '2': 'Tobi'}, game, collected='2026-12-01 10:00:00')
        newest = write_save(self.runs, 'r2', 'player', 'Before_the_gate-t9000', 9000, {'1': 'Ana', '2': 'Tobi'},
                            dict(game, played_ticks=126000), collected='2026-12-01 11:00:00')
        write_save(self.runs, 'r3', 'periodic', 'c1-t600', 600, {}, {'id': 'b' * 16, 'name': '', 'played_ticks': 600, 'tick_hz': 30},
                   collected='2026-11-30 09:00:00', mode='factions', players=3)
        listed = savedgames.games(self.runs)
        self.assertEqual([g['id'] for g in listed], ['a' * 16, 'b' * 16])
        self.assertEqual([s['label'] for s in listed[0]['saves']], ['Before_the_gate', 'Autosave'])
        self.assertEqual(listed[0]['newest']['save'], newest)
        rows = savedgames.page_rows(self.runs)
        self.assertEqual(rows[0]['name'], 'Friday coop')
        self.assertEqual((rows[0]['names'], rows[0]['played'], rows[0]['mode'], rows[0]['saves']), ('Ana, Tobi', '1:10', 'coop', 2))
        self.assertEqual(rows[0]['id'], hashlib.sha256(newest.read_bytes()).hexdigest()[:16])
        self.assertEqual((rows[1]['name'], rows[1]['names'], rows[1]['mode']), ('Autosave', 'Player 1, Player 2, Player 3', 'factions'))
        self.assertEqual(savedgames.find(self.runs, rows[0]['id'])['save'], newest)
        self.assertIsNone(savedgames.find(self.runs, 'f' * 16))
        self.assertIsNone(savedgames.find(self.runs, 'not an id'))

    def test_what_cannot_be_continued_is_not_listed(self):
        write_save(self.runs, 'r1', 'periodic', 'c1-t600', 600, open_slots=(3,), players=3)   # a drop-in game's
        gone = write_save(self.runs, 'r2', 'periodic', 'c1-t900', 900)
        gone.unlink()                                                                     # its file deleted
        (self.runs / 'r3/saves').mkdir(parents=True)
        (self.runs / 'r3/saves/c1-t5.json').write_text('{"format": "other"}')
        self.assertEqual(savedgames.scan(self.runs), [])
        self.assertEqual(savedgames.page_rows(Path(self.dir.name) / 'nowhere'), [])

    def test_an_older_save_without_a_game_is_a_game_of_its_run(self):
        write_save(self.runs, 'r1', 'periodic', 'c1-t600', 600)
        write_save(self.runs, 'r1', 'periodic', 'c1-t1200', 1200, collected='2026-12-01 10:10:00')
        listed = savedgames.games(self.runs)
        self.assertEqual(len(listed), 1)
        self.assertEqual(listed[0]['id'], 'run-r1')
        self.assertEqual(savedgames.slot_keys(listed[0]['newest']), {})   # no names: the slots go in join order

    def test_each_game_keeps_its_newest_autosaves_and_every_named_save(self):
        game = {'id': 'c' * 16, 'name': 'g', 'played_ticks': 0, 'tick_hz': 30}
        for i in range(5):
            write_save(self.runs, f'r{i}', 'periodic', f'c1-t{600 * (i + 1)}', 600 * (i + 1), game=game,
                       collected=f'2026-12-01 10:0{i}:00')
        write_save(self.runs, 'r0', 'player', 'mine-t100', 100, game=game, collected='2026-11-01 10:00:00')
        log = []
        self.assertEqual(savedgames.tidy(self.runs, keep=3, log=log.append), 2)
        kinds = sorted((s['kind'], s['tick']) for s in savedgames.scan(self.runs))
        self.assertEqual(kinds, [('periodic', 1800), ('periodic', 2400), ('periodic', 3000), ('player', 100)])
        self.assertIn('2 older autosave(s) deleted', log[0])

    def test_name_keys_ignore_case_and_spaces_and_name_no_one(self):
        self.assertEqual(savedgames.name_key(' Tobi '), savedgames.name_key('tobi'))
        self.assertNotEqual(savedgames.name_key('Tobi'), savedgames.name_key('Ana'))
        self.assertIsNone(savedgames.name_key(''))
        key = savedgames.name_key('Tobi')
        self.assertRegex(key, r'^[0-9a-f]{32}$')
        self.assertNotIn('tobi', key)
        e = {'names': {1: 'Ana', 2: 'Tobi', 3: 'Lior'}}
        self.assertEqual(savedgames.slot_keys(e), {'2': key, '3': savedgames.name_key('Lior')})   # slot 1 is the host's

    def test_the_host_is_told_when_its_name_is_another_players(self):
        names = {1: 'Ana', 2: 'Tobi'}
        self.assertEqual(savedgames.match_note(names, 'ana', 2), '')
        self.assertEqual(savedgames.match_note(names, 'Lior', 2), '')
        self.assertIn('You were player 2', savedgames.match_note(names, 'Tobi', 2))
        self.assertIn("Ana's ship", savedgames.match_note(names, 'Tobi', 2))

    def test_the_chat_name_a_profile_kept(self):
        profile = Path(self.dir.name) / 'profile'
        profile.mkdir()
        self.assertEqual(savedgames.profile_chat_name(profile), '')
        (profile / 'uidata.xml').write_text('<uidata><data>\nX4LAN_CHAT_SAVED = {[&quot;name&quot;]=&quot;Tobi \\&quot;T\\&quot;&quot;,}\n'
                                            '</data></uidata>', encoding='utf-8')
        self.assertEqual(savedgames.profile_chat_name(profile), 'Tobi "T"')
        (profile / 'uidata.xml').write_text('<uidata><data>\nX4LAN_CHAT_SAVED = {}\n</data></uidata>', encoding='utf-8')
        self.assertEqual(savedgames.profile_chat_name(profile), '')


class SidecarTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.root = Path(self.dir.name)

    def keeper(self, session, saved_game=None):
        context = {'session': session, 'recipe': {'kind': 'x4ls-play-recipe'}, 'spec': None, 'overlay': 'o'}
        return saves.Collector(self.root / 'run/saves', keep=2, tick_hz=30, log=lambda *_: None, context=context,
                               saved_game=saved_game)

    def periodic(self, keeper, tick=600):
        folder = self.root / 'profile/save'
        (folder / 'mpsave').mkdir(parents=True, exist_ok=True)
        body = b'world'
        (folder / f'mpsave/s{tick}.xml.gz').write_bytes(body)
        for slot, chat in ((1, 'Ana'), (2, 'Tobi%20K'), (3, '-')):
            keeper.line(1, f'[X4LAN] NATIVE_GATE SAVE_SLOT name=periodic-t{tick} tick={tick} slot={slot} player=50{slot} ship=100{slot} '
                           f'walking=0 inventory=- research=- active=- chat={chat} at={tick - 25}', folder)
        keeper.line(1, f'[X4LAN] NATIVE_GATE PERIODIC_SAVE saved tick={tick} file=mpsave/s{tick}.xml.gz bytes={len(body)} '
                       f'sha256={hashlib.sha256(body).hexdigest()} ms=100 at={tick + 1}', folder)
        keeper.poll()
        return json.loads((self.root / f'run/saves/c1-t{tick}.json').read_text())

    def test_a_save_names_its_players_and_a_new_game(self):
        data = self.periodic(self.keeper({'players': 3, 'mode': 'coop'}, {'name': 'Friday coop'}))
        self.assertEqual(data['names'], {'1': 'Ana', '2': 'Tobi K'})   # slot 3 told no name
        self.assertRegex(data['game']['id'], r'^[0-9a-f]{16}$')
        self.assertEqual((data['game']['name'], data['game']['played_ticks'], data['game']['tick_hz']), ('Friday coop', 600, 30))
        self.assertEqual(data['slots']['2']['chat'], 'Tobi K')

    def test_a_continued_sessions_saves_go_on_its_game(self):
        session = {'players': 2, 'mode': 'coop', 'saved_game': {'id': 'd' * 16, 'name': 'Old', 'played_ticks': 54000}}
        data = self.periodic(self.keeper(session))
        self.assertEqual((data['game']['id'], data['game']['name'], data['game']['played_ticks']), ('d' * 16, 'Old', 54600))

    def test_a_continued_session_names_its_game_and_the_time_played(self):
        sidecar = {'sha256': 'e' * 64, 'tick': 900, 'game': {'id': 'f' * 16, 'name': 'Friday coop', 'played_ticks': 54900}}
        self.assertEqual(milestone.saved_game_of(sidecar), {'id': 'f' * 16, 'name': 'Friday coop', 'played_ticks': 54900})
        older = milestone.saved_game_of({'sha256': '1' * 64, 'tick': 900})   # a save of an older build
        self.assertEqual(older, {'id': '1' * 16, 'name': '', 'played_ticks': 900})

    def test_chat_names_from_rows(self):
        self.assertEqual(saves.chat_name('Tobi%20K'), 'Tobi K')
        self.assertIsNone(saves.chat_name('-'))
        self.assertIsNone(saves.chat_name(None))
        self.assertEqual(saves.chat_name('%E2%9C%93ok'), '✓ok')


class RequestTests(unittest.TestCase):
    def test_continue_requests(self):
        request = netplay.parse_request('CONTINUE|1|0123456789abcdef|Friday coop')
        self.assertEqual((request.kind, request.public, request.save, request.name), ('CONTINUE', True, '0123456789abcdef', 'Friday coop'))
        self.assertEqual(netplay.request_text(request), 'CONTINUE|1|0123456789abcdef|Friday coop')
        self.assertEqual(netplay.parse_request('CONTINUE|0|0123456789abcdef').name, '')
        for bad in ('CONTINUE|2|0123456789abcdef|x', 'CONTINUE|0|0123|x', 'CONTINUE|0|0123456789ABCDEF|x', 'CONTINUE'):
            self.assertIsNone(netplay.parse_request(bad), bad)
        self.assertIn('save=0123456789abcdef', netplay.describe(request))
        from lockstep.launcher import steamplay
        helper = steamplay.HelperBackend(None)   # the Steam path: the session is made here, then X4 restarts into it
        self.assertTrue(helper.restart_for(request))
        self.assertIs(helper.handover_job(request), steamplay.ContinueHandOver)

    def test_the_session_config_carries_a_given_chat_name(self):
        overlay = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: __import__('shutil').rmtree(overlay, ignore_errors=True))
        (overlay / 'ui').mkdir()
        (overlay / 'ui/config.lua.append').write_text('X4LAN_CONFIG.port=@X4LANE_PORT@\n')
        text = lobby.session_config(overlay, [], 2, 1, 't' * 32, 2, None, None, '127.0.0.1', chat_name="Tobi's")
        self.assertIn("X4LAN_CONFIG.native_gate_chat_name = 'Tobi\\'s'", text)
        self.assertNotIn('native_gate_chat_name', lobby.session_config(overlay, [], 2, 1, 't' * 32, 2, None, None, '127.0.0.1'))

    def test_the_relay_stands_in_for_missing_players(self):
        o = session.Options(clients=3, overlay=None, snapshot=None, ticks=100, tick_hz=30, play=True, stand_in=(3,))
        command = session.relay_command(o, 47000, 't' * 32, Path('run'))
        self.assertEqual(command[command.index('--stand-in') + 1], '3')
        self.assertNotIn('--stand-in', session.relay_command(session.Options(clients=3, overlay=None, ticks=100, tick_hz=30, play=True),
                                                              47000, 't' * 32, Path('run')))
        self.assertEqual(nethost.missing_slots([{'slot': 1}, {'slot': 3}], 4), (2, 4))


class SlotMatchTests(unittest.TestCase):
    def game(self, keys=None, players_max=3):
        fields = master_games.parse_new_game({'name': 'g', 'public': False, 'release': 'r1', 'players_max': players_max,
                                              'session_sha256': 'a' * 64, 'slot_keys': keys})
        game = master_games.Game(game_id='0' * 16, code='K7QX3FNA', secret='s' * 32, host_ip='1.2.3.4', created=time.time(),
                                 heartbeat=time.monotonic(), changed=threading.Condition(), **fields)
        game.players[1] = master_games.Player(slot=1, ticket='t' * 32, host=True, ip='1.2.3.4', joined=0, seen=0)
        return game

    def take(self, game, slot):
        game.players[slot] = master_games.Player(slot=slot, ticket=str(slot) * 32, host=False, ip='5.6.7.8', joined=0, seen=0)

    def test_a_returning_player_gets_its_own_slot_and_a_newcomer_a_free_one(self):
        tobi, lior = savedgames.name_key('Tobi'), savedgames.name_key('Lior')
        game = self.game({'2': tobi, '3': lior})
        self.assertEqual(game.free_slot(lior), 3)        # Lior's own, though slot 2 is free
        self.take(game, 3)
        self.assertEqual(game.free_slot(savedgames.name_key('Newcomer')), 2)
        self.assertEqual(game.free_slot(lior), 2)        # its own is taken: the first free one
        self.assertEqual(game.free_slot(None), 2)

    def test_old_games_and_hosts_join_in_order(self):
        game = self.game()
        self.assertEqual(game.slot_keys, {})
        self.assertEqual(game.free_slot(savedgames.name_key('Lior')), 2)

    def test_slot_keys_are_checked(self):
        for bad in ({'1': 'a' * 32}, {'4': 'a' * 32}, {'2': 'Tobi'}, ['a' * 32]):
            with self.assertRaises(master_games.BadRequest, msg=str(bad)):
                self.game(bad)

    def test_the_lan_host_gives_the_saved_slot(self):
        host = netlan.GameHost.__new__(netlan.GameHost)
        host.clients, host.players, host.slot_keys = 3, {}, {3: savedgames.name_key('Lior')}
        self.assertEqual(host.slot_for({'name_key': savedgames.name_key('lior')}), 3)
        self.assertEqual(host.slot_for({'name_key': savedgames.name_key('Ana')}), 2)
        self.assertEqual(host.slot_for({}), 2)


class FlowTests(unittest.TestCase):
    def test_the_state_lists_the_saved_games_and_the_name_key_is_the_backends_name(self):
        runs = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: __import__('shutil').rmtree(runs, ignore_errors=True))
        write_save(runs, 'r1', 'player', 'mine-t100', 100, {'1': 'Ana', '2': 'Tobi'},
                   {'id': 'a' * 16, 'name': 'Friday', 'played_ticks': 100, 'tick_hz': 30})

        class Backend(netplay.Backend):
            def saved_games_folder(self):
                return runs

            def chat_name(self):
                return 'Tobi'

        flow = netplay.Flow.__new__(netplay.Flow)
        flow.backend, flow.state, flow.log = Backend(), netplay.State(), lambda *_: None
        flow.show_saved_games()
        rows = flow.state.view()['saved_games'] if isinstance(flow.state.view(), dict) and 'saved_games' in flow.state.view() \
            else flow.state.fields['saved_games']
        self.assertEqual(rows[0]['name'], 'Friday')
        self.assertIn('You were player 2', rows[0]['note'])
        self.assertEqual(flow.name_key(), savedgames.name_key('Tobi'))
        self.assertEqual(flow.saved_game(rows[0]['id'])['players'], 2)


if __name__ == '__main__':
    unittest.main()
