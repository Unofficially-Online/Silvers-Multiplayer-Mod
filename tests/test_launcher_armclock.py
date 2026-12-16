"""armclock: the master's clock from its answers' Date headers, and the load second by this PC's clock (X4MP_ARM_CLOCK).

Synthetic clocks and a fake master on 127.0.0.1 whose Date runs ahead of this PC's clock: none of this is evidence of
the load in the real game (that needs a live pair, OFF against ON)."""
import calendar
import email.utils
import math
import os
import sys
import threading
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock
import http.server

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import armclock, masterclient, netplay  # noqa: E402
from netplay_fake_master import FakeMaster  # noqa: E402

WALL0 = 1_800_000_000.0   # the fake wall clock at monotonic 0


ON = {'X4MP_ARM_CLOCK': '1'}   # the switch on (off by default until its live pair)

class Clocks:
    """A monotonic clock and a wall clock (WALL0 + mono + step) of this PC; the master's = wall + offset."""

    def __init__(self, offset, mono=1000.0):
        self.now = mono
        self.step = 0.0
        self.offset = offset

    def mono(self):
        return self.now

    def wall(self):
        return WALL0 + self.now + self.step

    def answer(self, fit, send, rtt=0.06, at=None, offset=None):
        """One answer sent at monotonic `send`, the master answering after `at` (default half the round trip)."""
        at = rtt / 2 if at is None else at
        master = WALL0 + send + at + self.step + (self.offset if offset is None else offset)
        return fit.add(send, send + rtt, math.floor(master))


def fitted(offset, count=24, rtt=0.06, spacing=0.37):
    clocks = Clocks(offset)
    fit = armclock.ClockFit(wall=clocks.wall, mono=clocks.mono)
    for i in range(count):
        clocks.answer(fit, clocks.now + i * spacing, rtt)
    clocks.now += count * spacing + 1
    return clocks, fit


class BestInterval(unittest.TestCase):
    def test_the_intersection_of_agreeing_answers(self):
        self.assertEqual(armclock.best_interval([(0.2, 1.0), (0.5, 1.5), (0.4, 1.2)]), (0.5, 1.0, 3, False))

    def test_an_outlier_is_left_out(self):
        low, high, agree, ambiguous = armclock.best_interval([(0.2, 1.0), (0.5, 1.5), (0.4, 1.2), (7.0, 8.0)])
        self.assertEqual((low, high, agree, ambiguous), (0.5, 1.0, 3, False))

    def test_two_disjoint_answers_are_ambiguous(self):
        self.assertTrue(armclock.best_interval([(0.0, 1.0), (2.0, 3.0)])[3])
        self.assertIsNone(armclock.best_interval([]))

    def test_touching_answers_agree(self):
        self.assertEqual(armclock.best_interval([(0.0, 1.0), (1.0, 2.0)]), (1.0, 1.0, 2, False))


class DateHeader(unittest.TestCase):
    def test_the_second_of_a_date_header(self):
        self.assertEqual(armclock.date_second('Tue, 15 Dec 2026 10:00:01 GMT'),
                         calendar.timegm((2026, 12, 15, 10, 0, 1)))
        for bad in ('', None, 'yesterday', 'Tue, 99 Foo 2026 xx GMT'):
            self.assertIsNone(armclock.date_second(bad), bad)


class Estimate(unittest.TestCase):
    def test_a_pc_behind_the_master(self):
        clocks, fit = fitted(1.147)
        estimate = fit.estimate()
        self.assertTrue(estimate.trusted)
        self.assertLessEqual(estimate.low, 1.147)
        self.assertGreaterEqual(estimate.high, 1.147)
        self.assertLess(estimate.half, 0.1)
        self.assertAlmostEqual(estimate.offset, 1.147, delta=0.1)
        lines = []
        self.assertEqual(armclock.arm_shift('', 5000, lines.append, environ=ON, fit=fit), 1)   # arms at 4999 here
        self.assertIn('this PC arms at 4999 by its own clock (shift +1 s)', lines[0])
        self.assertIn('load second 5000, master offset +1.1', lines[0])

    def test_a_pc_ahead_of_the_master(self):
        for offset, shift in ((-1.6, -2), (-0.7, -1), (2.4, 2)):
            _, fit = fitted(offset)
            self.assertEqual(armclock.arm_shift('', 5000, lambda line: None, environ=ON, fit=fit), shift, offset)

    def test_a_small_offset_is_left_alone(self):
        _, fit = fitted(0.3)
        lines = []
        self.assertEqual(armclock.arm_shift('', 5000, lines.append, environ=ON, fit=fit), 0)
        self.assertIn('within 0.5 s of the master: no shift', lines[0])

    def test_a_wide_interval_is_left_alone(self):
        _, fit = fitted(1.147, count=1, rtt=0.3)   # one answer: at least a second wide
        lines = []
        self.assertEqual(armclock.arm_shift('', 5000, lines.append, environ=ON, fit=fit), 0)
        self.assertIn('wider than +-0.5 s: no shift', lines[0])

    def test_no_answers_no_shift(self):
        lines = []
        self.assertEqual(armclock.arm_shift('http://nowhere.example:1', 5000, lines.append, environ=ON), 0)
        self.assertEqual(lines, ['netplay: arm clock: load second 5000: no Date answers from the master: no shift'])

    def test_the_switch_off_is_the_release(self):
        _, fit = fitted(1.147)
        lines = []
        self.assertEqual(armclock.arm_shift('', 5000, lines.append, environ={'X4MP_ARM_CLOCK': '0'}, fit=fit), 0)
        self.assertIn('off (X4MP_ARM_CLOCK not 1)', lines[0])
        self.assertFalse(armclock.on({}))   # off by default until the live pair
        self.assertTrue(armclock.on({'X4MP_ARM_CLOCK': '1'}))
        self.assertFalse(armclock.on({'X4MP_ARM_CLOCK': '0'}))

    def test_a_step_of_this_pcs_clock_keeps_the_answers(self):
        clocks, fit = fitted(1.147)
        clocks.step = 5.0                   # this PC's wall clock jumps 5 s ahead (NTP, the user)
        estimate = fit.estimate()
        self.assertTrue(estimate.trusted)
        self.assertAlmostEqual(estimate.offset, 1.147 - 5.0, delta=0.1)   # the master's clock minus the stepped one
        self.assertEqual(armclock.arm_shift('', 5000, lambda line: None, environ=ON, fit=fit), -4)

    def test_a_step_of_the_masters_clock_the_majority_wins(self):
        clocks, fit = fitted(1.147, count=6)
        clocks.offset = 4.147               # the master's clock stepped 3 s
        for i in range(10):
            clocks.answer(fit, clocks.now + i * 0.41)
        clocks.now += 6
        estimate = fit.estimate()
        self.assertTrue(estimate.trusted)
        self.assertEqual((estimate.agree, estimate.total), (10, 16))
        self.assertAlmostEqual(estimate.offset, 4.147, delta=0.1)

    def test_disagreeing_answers_without_a_majority_give_no_shift(self):
        clocks, fit = fitted(1.147, count=4)
        clocks.offset = 4.147
        for i in range(4):
            clocks.answer(fit, clocks.now + i * 0.41)
        clocks.now += 3
        lines = []
        self.assertEqual(armclock.arm_shift('', 5000, lines.append, environ=ON, fit=fit), 0)
        self.assertIn('the answers disagree: no shift', lines[0])

    def test_old_answers_age_out(self):
        clocks, fit = fitted(1.147)
        clocks.now += armclock.MAX_AGE_S + 10
        self.assertIsNone(fit.estimate())

    def test_a_long_poll_bounds_one_side(self):
        clocks = Clocks(1.147)
        fit = armclock.ClockFit(wall=clocks.wall, mono=clocks.mono)
        clocks.answer(fit, clocks.now, rtt=25.0, at=24.97)   # a lobby long poll: answered just before it came back
        estimate = fit.estimate()
        self.assertGreater(estimate.half, 10)                 # no shift from it alone ...
        self.assertLessEqual(estimate.low, 1.147)             # ... but its low bound is right and tight
        self.assertGreater(estimate.low, 1.147 - 1.1)


class Sharpen(unittest.TestCase):
    def test_timed_probes_bisect_to_about_half_a_round_trip(self):
        for offset in (1.147, -0.62, 0.05, 3.999):
            clocks = Clocks(offset)
            fit = armclock.ClockFit(wall=clocks.wall, mono=clocks.mono)
            probes = 0
            while True:
                at = fit.probe_send_at()
                if at is None:
                    break
                self.assertGreaterEqual(at, clocks.now)
                clocks.now = at
                clocks.answer(fit, at, rtt=0.08)
                clocks.now += 0.08
                probes += 1
                self.assertLess(probes, 12, offset)
            estimate = fit.estimate()
            self.assertLessEqual(estimate.half, armclock.PROBE_TARGET_HALF_S, offset)
            self.assertAlmostEqual(estimate.offset, offset, delta=armclock.PROBE_TARGET_HALF_S, msg=str(offset))
            self.assertLessEqual(probes, 8, offset)

    def test_a_fake_client_without_clock_probe_is_left_alone(self):
        stopped = threading.Event()
        waits = []
        armclock.sharpen(SimpleNamespace(base_url='http://x.example:1', health=lambda: {}), stopped,
                         sleep=lambda s: waits.append(s))
        self.assertEqual(waits, [])


class LocalArm(unittest.TestCase):
    def test_the_gate_arms_by_this_pcs_clock_the_round_keeps_the_masters(self):
        start = netplay.SessionStart(slot=2, clients=2, relay_host='127.0.0.1', port=1, token='0' * 32, arm_at=5000,
                                     overlay=Path('o'), snapshot=Path('s'), mode='relay', arm_shift=1)
        self.assertEqual((netplay.local_arm(start), start.arm_at), (4999, 5000))
        self.assertEqual(netplay.local_arm(SimpleNamespace(arm_at=5000)), 5000)   # LAN starts, older callers
        self.assertIsNone(netplay.local_arm(SimpleNamespace(arm_at=None)))


def master_date_ahead(seconds):
    """http.server's Date header as a master whose clock runs `seconds` ahead of this PC's."""
    def date_time_string(self, timestamp=None):
        return email.utils.formatdate(time.time() + seconds, usegmt=True)
    return mock.patch.object(http.server.BaseHTTPRequestHandler, 'date_time_string', date_time_string)


class AgainstAFakeMaster(unittest.TestCase):
    """MasterClient against the fake master on 127.0.0.1 (real HTTP, its Date header shifted): the answers feed the
    estimate, sharpen's probes narrow it, arm_shift gives the master's second by this PC's clock."""

    def run_master(self, ahead):
        master = FakeMaster()
        self.addCleanup(master.close)
        self.addCleanup(armclock.FITS.pop, armclock.key(master.base_url), None)
        client = masterclient.MasterClient(master.base_url, timeout=5)
        with master_date_ahead(ahead):
            client.health()
            fit = armclock.fit_for(client.base_url, make=False)
            self.assertIsNotNone(fit)
            stopped = threading.Event()
            thread = threading.Thread(target=armclock.sharpen, args=(client, stopped), daemon=True)
            with mock.patch.object(armclock, 'PROBE_FIRST_S', 0.0), mock.patch.dict(os.environ, ON):
                thread.start()
                end = time.time() + 15
                while time.time() < end and fit.estimate().half > armclock.PROBE_TARGET_HALF_S:
                    time.sleep(0.05)
            stopped.set()
            thread.join(5)
        return client, fit.estimate()

    def test_a_master_ahead_by_1147_ms(self):
        client, estimate = self.run_master(1.147)
        self.assertLessEqual(estimate.half, armclock.PROBE_TARGET_HALF_S)
        self.assertAlmostEqual(estimate.offset, 1.147, delta=0.15)
        lines = []
        self.assertEqual(armclock.arm_shift(client.base_url, 5000, lines.append, environ=ON), 1)
        self.assertIn('shift +1 s', lines[0])

    def test_a_master_on_this_pcs_clock(self):
        client, estimate = self.run_master(0.0)
        self.assertAlmostEqual(estimate.offset, 0.0, delta=0.15)
        self.assertEqual(armclock.arm_shift(client.base_url, 5000, lambda line: None, environ=ON), 0)

    def test_an_error_answer_counts_too(self):
        master = FakeMaster()
        self.addCleanup(master.close)
        self.addCleanup(armclock.FITS.pop, armclock.key(master.base_url), None)
        client = masterclient.MasterClient(master.base_url, timeout=5)
        with self.assertRaises(masterclient.MasterError):
            client.lobby('nogame', 't' * 32)
        self.assertEqual(armclock.fit_for(client.base_url, make=False).estimate().total, 1)


if __name__ == '__main__':
    unittest.main()
