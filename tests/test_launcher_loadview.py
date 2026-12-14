"""Every player's load, shown to every player (src/lockstep/launcher/loadview.py, loadui-1): synthetic tests of the
phases from the real X4 / relay log formats, the steps a launcher tells the lobby server, the host's lobby TCP answer,
the progress window's file and its drawing. No X4, no launcher, no server."""
import socket
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import loadview, netlan, netplay, progress, progresswin  # noqa: E402

FIRST = "[Init   ] 0.00 Loading saved game 'save_009', first pass"
SECOND = "[Init   ] 59.70 Loading saved game 'save_009', second pass"
GATE_ROW = '[X4LAN] NATIVE_GATE NAV_OCTREE tick=1 builds=3 build_us=31429260'
IN_GAME = '[X4LAN] NATIVE_GATE PILOT_INPUTS tick=46 slot=1'


class Clock:
    def __init__(self, now=1_800_000_000.0):
        self.now = now

    def __call__(self):
        return self.now


def coded(phase, in_s, load_s, age=0):
    return dict(loadview.step_for(phase, in_s, load_s), age_s=age)


def answer(*rows, load_steps=False):
    out = {'players': [dict(slot=slot, **({'step': step} if step else {}), **extra) for slot, step, extra in rows]}
    if load_steps:
        out['load_steps'] = True
    return out


class Steps(unittest.TestCase):
    def test_a_phase_fits_the_servers_step_and_comes_back(self):
        for phase in loadview.PHASES:
            step = loadview.step_for(phase, 12.7, 130)
            self.assertIn(step['what'], netplay.STEPS)
            self.assertLessEqual(len(step['why']), netplay.STEP_WHY_MAX)
            self.assertTrue(0 <= step['done'] <= 1)
            self.assertEqual(netplay.clean_step(step), step)          # what a server / LAN host keeps of it
            self.assertEqual(loadview.parse_step(step), (phase, 12, 130, True))
        self.assertEqual(loadview.step_for('menu', 3, -1)['why'], 'lv1 menu 3 -1')

    def test_older_steps_say_a_phase_without_time(self):
        self.assertEqual(loadview.parse_step({'what': 'x4'}), ('x4', 0, None, False))
        self.assertEqual(loadview.parse_step({'what': 'ready', 'age_s': 300}), ('menu', 0, None, False))
        self.assertIsNone(loadview.parse_step({'what': 'error', 'why': 'lv1 nonsense 1 2'}))
        self.assertIsNone(loadview.parse_step('x'))


class ThreePlayers(unittest.TestCase):
    """The host (this PC, slot 1) and two joiners at different phases; one goes silent; the list clears at the first
    steps."""

    def setUp(self):
        self.clock = Clock()
        self.board = loadview.Board(1, 3, arm_at=self.clock.now, clock=self.clock)
        self.board.names([{'slot': 1, 'name': 'Host', 'host': True}, {'slot': 2, 'name': 'Quick'},
                          {'slot': 3, 'name': 'Slow'}])

    def rows(self):
        return {row['slot']: row for row in self.board.view()['rows']}

    def test_phases_ticks_and_the_slowest_named(self):
        self.assertEqual(self.rows()[1]['phase'], 'menu')
        self.assertEqual(self.rows()[2]['state'], 'unknown')        # nothing heard yet
        self.clock.now += 1
        self.board.client_line(FIRST)
        self.clock.now += 50
        self.board.client_line(SECOND)
        self.board.take_master(answer((2, coded('prep', 5, 50, age=1), {}), (3, coded('read', 49, 50, age=1), {})),
                               self.clock.now)
        rows = self.rows()
        self.assertEqual((rows[1]['phase'], rows[1]['done']), ('build', 2))
        self.assertEqual((rows[2]['phase'], rows[2]['done']), ('prep', 3))
        self.assertEqual((rows[3]['phase'], rows[3]['done'], rows[3]['time']), ('read', 1, '0:50 in this step'))
        head = self.board.view()['head']
        self.assertTrue(head.startswith('Waiting for Slow: loading the saved game (reading, 1 of 2)'), head)
        self.assertIn('0:51 so far', head)
        self.assertTrue(rows[1]['you'] and rows[1]['name'] == 'You')

    def test_the_relay_says_who_is_loaded_and_the_load_time(self):
        self.clock.now += 70
        self.board.take_master(answer((2, coded('prep', 5, 70), {}), (3, coded('build', 9, 70), {})), self.clock.now)
        self.board.relay_line('NATIVE_GATE STALL slot=3 tick=0 waited_ms=1006 at=x')
        rows = self.rows()
        self.assertEqual([rows[k]['state'] for k in (1, 2, 3)], ['ready', 'ready', 'loading'])
        self.assertEqual(rows[2]['time'], 'loaded in 1:10')
        self.assertEqual(rows[1]['done'], 5)
        self.board.relay_line('NATIVE_GATE STALL slot=1 tick=139 waited_ms=1006')   # a later stall: not the load's
        self.assertEqual(self.rows()[1]['state'], 'ready')

    def test_a_silent_launcher_is_marked_with_since_when(self):
        self.board.take_master(answer((2, coded('build', 3, 40), {}), (3, coded('read', 39, 40), {})), self.clock.now)
        self.clock.now += loadview.SILENT_S - 1
        self.board.take_master(answer((2, coded('prep', 2, 59), {}), (3, coded('read', 39, 40, age=19), {})),
                               self.clock.now)
        self.assertEqual(self.rows()[3]['state'], 'loading')
        self.clock.now += 5
        rows = self.rows()
        self.assertEqual(rows[3]['state'], 'silent')
        self.assertIn('silent since', rows[3]['time'])
        self.assertEqual(rows[2]['state'], 'loading')             # spoke 5 s ago
        self.assertEqual(self.board.view()['head'], 'Waiting for Slow: no word from its launcher for a while.')
        # it speaks again: no longer silent
        self.board.take_master(answer((3, coded('build', 1, 65), {})), self.clock.now)
        self.assertEqual(self.rows()[3]['state'], 'loading')

    def test_an_old_ready_step_is_no_sign_of_life(self):
        """Before the load a joiner said 'ready' once (its age grows): at the menu, never 'silent' for that."""
        self.board.take_master(answer((2, {'what': 'ready', 'age_s': 400}, {})), self.clock.now)
        self.clock.now += 60
        row = self.rows()[2]
        self.assertEqual((row['phase'], row['state']), ('menu', 'loading'))

    def test_the_list_clears_at_the_first_steps(self):
        self.board.client_line(FIRST)
        self.board.client_line(SECOND)
        self.board.client_line(GATE_ROW)
        self.assertEqual(self.rows()[1]['phase'], 'prep')
        self.board.client_line(IN_GAME)
        self.assertIsNone(self.board.view())
        board = loadview.Board(2, 3, arm_at=self.clock.now, clock=self.clock)
        board.relay_line('NATIVE_GATE tick=60 failure=none done=False')
        self.assertIsNone(board.view())

    def test_a_gate_row_before_the_second_pass_is_not_preparing(self):
        self.board.client_line('[X4LAN] NATIVE_GATE SESSION_WATCH host_seen slot=2 host=1 tick=1')
        self.assertEqual(self.rows()[1]['phase'], 'menu')

    def test_the_host_without_a_server_that_passes_its_step(self):
        board = loadview.Board(2, 3, arm_at=self.clock.now, clock=self.clock)
        board.take_master(answer((1, None, {'host': True, 'name': 'Host'}), (3, coded('read', 2, 2), {})), self.clock.now)
        host = {row['slot']: row for row in board.view()['rows']}[1]
        self.assertEqual(host['state'], 'unknown')
        self.assertIn("does not pass on the host's progress", host['label'])
        board.take_master(answer((1, coded('build', 1, 30), {'host': True}), load_steps=True), self.clock.now)
        self.assertEqual({row['slot']: row for row in board.view()['rows']}[1]['phase'], 'build')

    def test_older_news_does_not_win(self):
        self.board.take_master(answer((2, coded('prep', 1, 60, age=0), {})), self.clock.now)
        self.board.take_rows([{'slot': 2, 'step': loadview.step_for('read', 1, 30), 'quiet_s': 30}], self.clock.now)
        self.assertEqual(self.rows()[2]['phase'], 'prep')

    def test_export_and_take_rows_agree(self):
        self.clock.now += 80
        self.board.take_master(answer((2, coded('prep', 5, 80), {}), (3, coded('build', 9, 80), {})), self.clock.now)
        self.board.relay_line('NATIVE_GATE STALL slot=3 tick=0 waited_ms=1006')
        joiner = loadview.Board(3, 3, arm_at=self.board.arm_at, clock=self.clock)
        self.clock.now += 3
        joiner.take_rows(self.board.export(), self.clock.now)
        rows = {row['slot']: row for row in joiner.view()['rows']}
        self.assertEqual((rows[1]['name'], rows[1]['host'], rows[1]['state'], rows[1]['time']),
                         ('Host', True, 'ready', 'loaded in 1:20'))
        self.assertEqual(rows[3]['you'], True)                     # its own row stays its own
        self.assertEqual(rows[3]['phase'], 'menu')


class ShareTests(unittest.TestCase):
    def test_the_phase_is_told_at_once_and_again_every_refresh(self):
        clock = Clock()
        sent = []
        loadview.begin(2, 2, arm_at=clock.now, clock=clock)
        try:
            share = loadview.Share(send=sent.append, clock=clock, log=lambda text: None)
            share.tick()
            clock.now += 1
            share.tick()
            self.assertEqual(len(sent), 1)
            loadview.client_line(1, FIRST)
            share.tick()
            self.assertEqual([loadview.parse_step(step)[0] for step in sent], ['menu', 'read'])
            clock.now += loadview.REFRESH_S
            share.tick()
            self.assertEqual(len(sent), 3)
            loadview.client_line(1, IN_GAME)
            clock.now += loadview.REFRESH_S
            share.tick()
            self.assertEqual(len(sent), 3)                          # the game runs: nothing more
        finally:
            loadview.end()

    def test_the_hosts_step_on_an_older_server_turns_off(self):
        calls = []

        class Refused(OSError):
            status, code = 403, 'forbidden'

        def send(step):
            calls.append(step)
            raise Refused('forbidden')
        sender = netplay.StepSender(send, (OSError,), log=lambda text: None, inline=True, host=True)
        sender.put('load', 0.25, None, 'lv1 read 1 1')
        sender.put('load', 0.5, None, 'lv1 build 1 9')
        self.assertTrue(sender.off)
        self.assertEqual(len(calls), 1)


class HostLobbyAnswers(unittest.TestCase):
    """A LAN (or direct) joiner asks the host's lobby TCP: its phase in, every phase out."""

    def test_a_round_trip(self):
        import netplay_fakes as fakes
        folder = fakes.Folder()
        port = fakes.free_port_pair()
        allow = netlan.AllowList(folder.path / 'allow.txt')
        host = netlan.GameHost(port, 3, 'rel-1', 'kit-1', allow, log=lambda text: None, token='ab' * 16)
        clock = Clock()
        loadview.begin(1, 3, arm_at=clock.now, clock=clock)
        stop = threading.Event()

        def serve():
            while not stop.is_set():
                host.poll()
                time.sleep(0.01)
        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        try:
            ask = loadview.ask_host([('127.0.0.1', port + 1)], 'ab' * 16, 2)
            rows = ask(loadview.step_for('build', 4, 40))
            got = {row['slot']: row for row in rows}
            self.assertEqual(loadview.parse_step(got[2]['step'])[0], 'build')
            self.assertEqual(loadview.parse_step(got[1]['step'])[0], 'menu')
            self.assertIsNone(loadview.ask_host([('127.0.0.1', port + 1)], 'cd' * 16, 2)(None))   # wrong key: refused
            self.assertIsNone(loadview.ask_host([('127.0.0.1', port + 1)], 'ab' * 16, 1)(None))   # the host's own slot
            self.assertIsNone(loadview.ask_host([('127.0.0.1', port + 1)], 'é' * 4, 2)(None))     # not ASCII: refused, no error
            self.assertEqual(len(loadview.ask_host([('127.0.0.1', port + 1)], 'ab' * 16, 3)(None)), 3)   # the host still answers
        finally:
            stop.set()
            thread.join(2)
            loadview.end()
            host.close()
            folder.cleanup()


class RoundWaitsForPlayersOnTheirWay(unittest.TestCase):
    """The round after a restart starts START_AFTER_S after hosting without a missing player, but not while that
    player's launcher said it is on its way back (the lobby's away rows): then at most START_HOLD_MAX_S."""

    def job(self):
        from types import SimpleNamespace
        logs = []
        job = SimpleNamespace(config=SimpleNamespace(start_after=90), saved={'names': {}},
                              flow=SimpleNamespace(log=logs.append))
        return job, logs

    def test_on_the_way_is_waited_for_and_silent_is_not(self):
        from unittest import mock
        from lockstep.launcher import nethost, rejoin
        job, logs = self.job()
        game = {'hosting_since': 1000.0}
        restarting = [{'slot': 3, 'step': {'what': 'restart', 'age_s': 40}}]
        with mock.patch('time.time', return_value=1000.0 + 89):
            self.assertFalse(nethost.HostJob.start_after_due(job, game, ()))
        with mock.patch('time.time', return_value=1000.0 + 91):
            self.assertTrue(nethost.HostJob.start_after_due(job, game, ()))                   # nobody heard of: left out
            self.assertFalse(nethost.HostJob.start_after_due(job, game, restarting))          # on its way: waited for
            self.assertTrue(nethost.HostJob.start_after_due(job, game, [{'slot': 3, 'step': {'what': 'error'}}]))
        self.assertEqual(len([line for line in logs if 'waits for player(s) 3' in line]), 1)
        with mock.patch('time.time', return_value=1000.0 + rejoin.START_HOLD_MAX_S):
            self.assertTrue(nethost.HostJob.start_after_due(job, game, restarting))           # never for good


class Window(unittest.TestCase):
    def feed(self, clock, folder):
        feed = progress.Feed(Path(folder) / 'p.json', log=lambda text: None, launch=False, clock=clock)
        feed.begin('join', {'players': 3, 'slot': 2})
        return feed

    def test_the_board_is_in_the_file_only_while_the_load_is_shown(self):
        clock = Clock()
        with tempfile.TemporaryDirectory() as folder:
            feed = self.feed(clock, folder)
            board = loadview.begin(2, 3, arm_at=clock.now, clock=clock)
            try:
                board.take_master(answer((1, None, {'host': True}), (3, coded('read', 1, 1), {})), clock.now)
                self.assertNotIn('loads', feed.snapshot())            # not at the load yet
                self.assertTrue(feed.snapshot()['hide_when_x4'])
                feed.tracker.enter('loading')
                snap = feed.snapshot()
                self.assertEqual([row['slot'] for row in snap['loads']['rows']], [1, 2, 3])
                self.assertFalse(snap['hide_when_x4'])                 # the banner stays over X4 during the load
                board.client_line(IN_GAME)
                self.assertNotIn('loads', feed.snapshot())
            finally:
                loadview.end()

    @unittest.skipUnless(sys.platform == 'win32', 'GDI drawing')
    def test_the_banner_and_the_window_draw_it(self):
        clock = Clock()
        board = loadview.Board(1, 3, arm_at=clock.now, clock=clock)
        board.names([{'slot': 1, 'name': 'Host', 'host': True}])
        clock.now += 130
        board.take_master(answer((2, coded('prep', 5, 130), {'name': 'Quick'}),
                                 (3, coded('build', 30, 130, age=40), {'name': 'Slow'})), clock.now)
        snap = {'state': 'active', 'title': 'Joining the game', 'step': 'loading', 'steps': [], 'fraction': 0.5,
                'loads': board.view()}
        self.assertEqual({row['state'] for row in snap['loads']['rows']}, {'loading', 'silent'})
        small = progresswin.render(snap, 1.0, True)
        large = progresswin.render(snap, 1.0, False)
        self.assertGreater(small[1], 120)                           # the title, the line and three rows
        self.assertGreater(large[1], small[1])



class ProgressWindowZOrderTest(unittest.TestCase):
    """Several launchers' progress windows on one PC (13 Dec: "the loading bars fight to get on top of the other
    window"): a window raises itself to the top when it appears or when a window other than a progress window covers
    it, never at every update only to pass the other progress windows. Synthetic: user32 mocked."""

    def flags_of_updates(self, covered_answers):
        from unittest import mock
        app = progresswin.App('unused.json', 0)
        app.hwnd = 7
        calls = []
        user32 = mock.MagicMock()
        user32.SetWindowPos.side_effect = lambda hwnd, after, x, y, w, h, flags: calls.append((after, flags))
        answers = iter(covered_answers)
        with mock.patch.object(progresswin, 'user32', user32), mock.patch.object(progresswin, 'W', mock.MagicMock(HWND=lambda v: v)), \
                mock.patch.object(progresswin, 'covered', lambda hwnd: next(answers)), \
                mock.patch.object(app, 'read'), mock.patch.object(app, 'decide', return_value=(True, False, False)), \
                mock.patch.object(app, 'place', return_value=(0, 0, 900, 300)):
            for _ in range(len(covered_answers) + 1):   # the first one shows the window: no question asked
                app.update()
        return calls

    def test_raised_when_shown_and_when_covered_never_else(self):
        calls = self.flags_of_updates([False, False, True, False])
        topmost = [after == progresswin.HWND_TOPMOST and not flags & progresswin.SWP_NOZORDER for after, flags in calls]
        self.assertEqual(topmost, [True, False, False, True, False])
        for after, flags in calls:
            self.assertTrue(flags & progresswin.SWP_NOACTIVATE)


if __name__ == '__main__':
    unittest.main()
