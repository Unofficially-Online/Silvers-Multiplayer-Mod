"""The relay's own timing rows (native_gate_relay.RelayTiming), the launcher's copy of the slow ones, and the priority
of the launcher and its relay (src/lockstep/launcher/priority.py). Synthetic: no X4, no relay process."""
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
sys.path.insert(0, str(ROOT/'src'))
import native_gate_relay as relay  # noqa: E402
from lockstep.launcher import priority, session  # noqa: E402


def fields(row):
    return dict(word.split('=', 1) for word in row.split()[2:])


class RelayTimingTests(unittest.TestCase):
    def window(self, timing, start_tick, ticks, step=1/30, gap_at=None, gap=0.0, wait=0.0):
        """Feed `ticks` released ticks: a loop round every step, one slow round at gap_at, each tick released `wait`
        after its last report."""
        now = 100.0 + start_tick*step
        for tick in range(start_tick, start_tick+ticks):
            now += gap if tick == gap_at else step
            timing.loop(now)
            timing.released(now, {1: now-wait-0.002, 2: now-wait})
        return now

    def test_quiet_window_is_not_slow(self):
        timing = relay.RelayTiming()
        self.window(timing, 1, 59)
        self.assertIsNone(timing.row(59, True))
        timing.loop(100.0 + 61/30)
        timing.released(100.0 + 61/30, {1: 100.0 + 61/30})
        row = timing.row(60, True)
        f = fields(row)
        self.assertTrue(row.startswith('NATIVE_GATE RELAY_TIMING tick=60 '))
        self.assertEqual(f['ticks'], '60')
        self.assertEqual(f['slow'], '0')
        self.assertEqual(f['loop_gaps_slow'], '0')
        self.assertLess(int(f['loop_gap_max_ms']), 40)
        self.assertEqual(f['release_wait_max_ms'], '0')

    def test_starved_loop_is_slow_and_window_restarts(self):
        timing = relay.RelayTiming()
        self.window(timing, 1, 60, gap_at=30, gap=1.4)
        f = fields(timing.row(60, False))
        self.assertEqual(f['slow'], '1')
        self.assertEqual(f['loop_gaps_slow'], '1')
        self.assertEqual(f['loop_gap_max_ms'], '1400')
        self.assertEqual(f['recv_late_max_ms'], '-')   # no emulated link
        self.assertEqual(f['send_late_max_ms'], '-')
        # the next window starts clean but keeps the round clock (its first gap counts)
        self.window(timing, 61, 60)
        f = fields(timing.row(120, False))
        self.assertEqual(f['slow'], '0')
        self.assertLess(int(f['loop_gap_max_ms']), 40)

    def test_late_delayed_datagrams_and_held_release(self):
        timing = relay.RelayTiming()
        self.window(timing, 1, 60)
        timing.received(10.0, 10.08)
        timing.sent(11.0, 11.01)
        f = fields(timing.row(60, True))
        self.assertEqual((f['recv_late_max_ms'], f['send_late_max_ms'], f['slow']), ('80', '10', '1'))
        timing = relay.RelayTiming()
        self.window(timing, 1, 60, wait=0.3)
        f = fields(timing.row(60, True))
        self.assertEqual((f['release_wait_max_ms'], f['slow']), ('300', '1'))

    def test_row_after_a_jump_names_the_next_multiple(self):
        timing = relay.RelayTiming()
        self.window(timing, 1, 70)
        self.assertIsNotNone(timing.row(70, True))
        self.assertIsNone(timing.row(119, True))
        self.assertIsNotNone(timing.row(120, True))

    def test_launcher_copies_only_slow_rows(self):
        head, tail = session.RELAY_TIMING_SLOW
        slow = 'NATIVE_GATE RELAY_TIMING tick=60 ticks=60 loop_gap_max_ms=1400 loop_gaps_slow=1 recv_late_max_ms=- ' \
               'send_late_max_ms=- release_wait_max_ms=0 slow=1'
        self.assertTrue(slow.startswith(head) and slow.endswith(tail))
        quiet = slow.replace('slow=1', 'slow=0')
        self.assertFalse(quiet.startswith(head) and quiet.endswith(tail))


class PriorityTests(unittest.TestCase):
    def test_on_by_default_on_windows(self):
        self.assertTrue(priority.wanted({}))
        self.assertEqual(priority.relay_flags({}, nt=True), priority.ABOVE_NORMAL_PRIORITY_CLASS)
        self.assertEqual(getattr(subprocess, 'ABOVE_NORMAL_PRIORITY_CLASS', priority.ABOVE_NORMAL_PRIORITY_CLASS),
                         priority.ABOVE_NORMAL_PRIORITY_CLASS)

    def test_switch_off_keeps_the_old_behaviour(self):
        for value in ('normal', 'off', '0', 'false', 'NO', ' Normal '):
            env = {priority.ENV: value}
            self.assertFalse(priority.wanted(env), value)
            self.assertEqual(priority.relay_flags(env, nt=True), 0)
            self.assertFalse(priority.raise_own(env))

    def test_nothing_elsewhere(self):
        self.assertEqual(priority.relay_flags({}, nt=False), 0)

    def test_every_relay_start_uses_it(self):
        for name in ('session.py', 'serve.py', 'lobby.py', 'netlobby.py'):
            text = (ROOT/'src/lockstep/launcher'/name).read_text(encoding='utf-8')
            self.assertIn('creationflags=priority.relay_flags()', text, name)
            self.assertIn('priority.raise_own(log=log)', text, name)


if __name__ == '__main__':
    unittest.main()
