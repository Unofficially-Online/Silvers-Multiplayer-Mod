"""netlobby's resync in place (0.26.5.2): the lobby's X4 kept for the next round, the gate DLL copies, the session's
in-place lines, the start-menu step and every fallback to the restart of before. X4 is a fake here; the profile folder is
a temporary one (never a real profile)."""
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import netkit, netlobby  # noqa: E402


class Proc:
    def __init__(self, pid=4242, code=None):
        self.pid, self.code = pid, code

    def poll(self):
        return self.code


class Game:
    """LobbyGame's surface for the in-place steps."""

    def __init__(self, root):
        self.root = Path(root)
        self.target = self.root / 'view' / 'x4_lan_lab'
        for part in ('native', 'ui', 'lobby'):
            (self.target / part).mkdir(parents=True, exist_ok=True)
        (self.target / 'native' / 'x4lan_gate_64.dll').write_bytes(b'MZ' + bytes(100))
        self.profile = self.root / 'profile'
        self.profile.mkdir()
        self.log_path = self.profile / 'x4ls-c1.log'
        self.log_path.write_text('Entering startmenu\nround one\n', encoding='utf-8')
        self.profile_id = 45852
        self.proc = Proc()
        self.lock = threading.RLock()
        self.files = ['ui/native_gate_probe.lua']
        self.generation = 1
        self.played = 0
        self.again = False
        self.log_from = None

    def open(self):
        return self.proc.poll() is None

    def single(self):
        return False


class Options:
    show = True


class InPlace(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.game = Game(self.tmp.name)
        self.lines = []
        patch = mock.patch.object(netlobby.profile, 'profile_dir', lambda pid: self.game.profile)
        patch.start()
        self.addCleanup(patch.stop)
        self.addCleanup(self.tmp.cleanup)
        memory = mock.patch.object(netkit, 'available_memory', return_value=16 << 30)
        memory.start()
        self.addCleanup(memory.stop)
        netlobby.HANDED[0] = None

    def log(self, text):
        self.lines.append(text)

    def test_every_session_names_the_kits_three_switches(self):
        text = netlobby.inplace_lines(3)
        for line in ('native_gate_again = 8', 'native_gate_again_evict = true', 'native_gate_again_release_players = true',
                     'native_gate_inplace_left = 3'):
            self.assertIn('X4LAN_CONFIG.' + line, text)
        self.assertNotIn('inplace_left', netlobby.inplace_lines(0))
        self.assertIn('native_gate_again = 8', netlobby.inplace_lines(0))   # the same switches on every PC

    def test_the_copies_are_byte_copies_made_once(self):
        self.assertTrue(netlobby.make_copies(self.game.target, self.log))
        dll = (self.game.target / 'native' / 'x4lan_gate_64.dll').read_bytes()
        for n in range(2, 10):
            self.assertEqual((self.game.target / 'native' / f'x4lan_gate_64_{n}.dll').read_bytes(), dll)
        self.lines.clear()
        self.assertTrue(netlobby.make_copies(self.game.target, self.log))
        self.assertEqual(self.lines, [])

    def test_a_fresh_x4s_session_counts_and_writes_nothing_in_the_profile(self):
        start = mock.Mock(arm_at=1800000000)
        self.assertEqual(netlobby.inplace_prepare(self.game, start, False, self.log), 8)
        self.assertEqual(self.game.played, 1)
        self.assertFalse((self.game.profile / netlobby.ARM_AGAIN_FILE).exists())
        with mock.patch.dict('os.environ', {netlobby.INPLACE_SWITCH: '0'}):
            self.assertEqual(netlobby.inplace_prepare(self.game, start, False, self.log), 0)

    def test_a_kept_x4s_next_copy_loads_at_the_rounds_second(self):
        self.game.played = 1
        left = netlobby.inplace_prepare(self.game, mock.Mock(arm_at=1800000123), True, self.log)
        self.assertEqual(left, 7)
        self.assertEqual((self.game.profile / netlobby.ARM_AGAIN_FILE).read_text(), '1800000123 4000000000\n')
        self.assertFalse(self.game.again)

    def menu_reached_later(self):
        def later():
            for _ in range(100):
                if (self.game.profile / netlobby.MENU_NOW_FILE).exists():
                    with open(self.game.log_path, 'a', encoding='utf-8') as f:
                        f.write('AGAIN menu_now\nEntering startmenu\n')
                    return
                time.sleep(0.02)
        thread = threading.Thread(target=later)
        thread.start()
        return thread

    def test_the_start_menu_step(self):
        size = self.game.log_path.stat().st_size
        thread = self.menu_reached_later()
        why = netlobby.to_start_menu(Options(), self.game, self.log, wait_s=5, poll_s=0.01)
        thread.join()
        self.assertIsNone(why)
        self.assertTrue(self.game.again)
        self.assertEqual(self.game.log_from, (1, size))   # the round's old 'Entering startmenu' does not count
        self.assertFalse((self.game.profile / netlobby.MENU_NOW_FILE).exists())
        config = (self.game.target / 'ui' / 'config.lua').read_text()
        self.assertIn('enabled = false', config)
        self.assertNotIn('session = true', config)
        self.assertNotIn("'session'", (self.game.target / 'lobby' / 'state.lua').read_text())
        self.assertEqual(netlobby.log_start(self.game), size)

    def test_no_start_menu_in_time_or_x4_gone_is_said(self):
        self.assertIn('not at its start menu', netlobby.to_start_menu(Options(), self.game, self.log, wait_s=0.05, poll_s=0.01))
        self.assertFalse((self.game.profile / netlobby.MENU_NOW_FILE).exists())
        self.game.proc = Proc(code=1)
        self.assertIn('exited', netlobby.to_start_menu(Options(), self.game, self.log, wait_s=1, poll_s=0.01))

    def test_refusals(self):
        self.game.played = 1
        self.assertEqual(netlobby.inplace_refusal(self.game), 'the gate DLL copies are missing')
        netlobby.make_copies(self.game.target, self.log)
        self.assertIsNone(netlobby.inplace_refusal(self.game))
        self.game.played = 9
        self.assertIn('all 8 gate DLL copies', netlobby.inplace_refusal(self.game))
        self.game.played = 1
        with mock.patch.object(netkit, 'available_memory', return_value=1 << 30):
            self.assertIn('memory', netlobby.inplace_refusal(self.game))
        with mock.patch.dict('os.environ', {netlobby.INPLACE_SWITCH: '0'}):
            self.assertIn('X4MP_INPLACE=0', netlobby.inplace_refusal(self.game))

    def result(self):
        return {'outcome': 'restart after a desync', 'rejoin': {'role': 'join', 'where': {'code': 'ABCD'}},
                'rejoin_info': {'mode': 'master', 'code': 'ABCD'}}

    def test_hand_over_keeps_x4_or_says_the_restart(self):
        flow = mock.Mock()
        flow.state.text.return_value = 'return {}\n'
        with mock.patch.object(netlobby.rejoin, 'next_round', return_value='JOINCODE|ABCD'):
            self.assertFalse(netlobby.hand_over(Options(), flow, self.game, {'outcome': 'played'}, self.log))
            self.game.played = 1   # no copies: the restart, said
            with mock.patch.object(netlobby.time, 'sleep'):
                self.assertFalse(netlobby.hand_over(Options(), flow, self.game, self.result(), self.log))
            self.assertTrue(any(netkit.RESTART_MARK in line for line in self.lines))
            self.assertIn('closes this time', flow.state.stick.call_args.kwargs['resync']['text'])
            netlobby.make_copies(self.game.target, self.log)
            thread = self.menu_reached_later()
            with mock.patch.object(netlobby, 'INPLACE_MENU_WAIT_S', 5):
                self.assertTrue(netlobby.hand_over(Options(), flow, self.game, self.result(), self.log))
            thread.join()
            self.assertIs(netlobby.HANDED[0], self.game)
            with mock.patch.object(netlobby, 'to_start_menu', side_effect=OSError('disk')), \
                    mock.patch.object(netlobby.time, 'sleep'):   # any error: the restart of before
                self.assertFalse(netlobby.hand_over(Options(), flow, self.game, self.result(), self.log))
        with mock.patch.object(netlobby.rejoin, 'next_round', return_value=None):   # no next round: nothing kept
            self.assertFalse(netlobby.hand_over(Options(), flow, self.game, self.result(), self.log))

    def test_rounds_pass_the_kept_x4_on_and_close_it_when_no_round_comes(self):
        calls, killed = [], []

        def run_once(o, log, kept=None):
            calls.append(kept)
            if len(calls) == 1:
                netlobby.HANDED[0] = self.game
            return {'outcome': 'played'}
        steps = iter([object(), None])
        with mock.patch.object(netlobby, 'run_once', run_once), \
                mock.patch.object(netlobby, 'next_round_options', lambda o, r, log=print: next(steps)), \
                mock.patch.object(netlobby.session, 'kill', killed.append):
            netlobby.run_rounds(object(), self.log)
        self.assertEqual(calls, [None, self.game])
        self.assertEqual(killed, [])   # the second round took it (and did not hand it on): not killed here
        calls.clear()
        steps = iter([None])

        def run_once_keeps(o, log, kept=None):
            netlobby.HANDED[0] = self.game
            return {'outcome': 'played'}
        with mock.patch.object(netlobby, 'run_once', run_once_keeps), \
                mock.patch.object(netlobby, 'next_round_options', lambda o, r, log=print: next(steps)), \
                mock.patch.object(netlobby.session, 'kill', killed.append):
            netlobby.run_rounds(object(), self.log)
        self.assertEqual(killed, [self.game.proc.pid])


if __name__ == '__main__':
    unittest.main()
