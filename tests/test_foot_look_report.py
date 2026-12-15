"""tools/dev/foot_look_report.py on synthetic rows (no X4): the lag and the gain of each eye, the evenness."""
import io
import math
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'tools', 'dev'))
import foot_look_report as flr  # noqa: E402


def rows(lag_drawn, gain_drawn, lag_sim, gain_sim, fps=120.0, jitter=0.0):
    """A look at 100 units/s from 1 s to 3 s, then -60 units/s to 4.5 s; each eye the look sent lag earlier times gain."""
    def sent(t):
        if t <= 1.0:
            return 0.0
        if t <= 3.0:
            return 100.0 * (t - 1.0)
        return 200.0 - 60.0 * (min(t, 4.5) - 3.0)
    out, t, n = [], 0.0, 0
    while t < 6.0:
        yaw = gain_drawn * 0.004 * sent(t - lag_drawn)
        syaw = gain_sim * 0.004 * sent(t - lag_sim)
        out.append('[X4LAN] NATIVE_GATE WALK_SMOOTH_ROW seq=%d tick=%d interval_ms=8 d=0 e=0 pick=1 pose=1 x=0 y=0 z=0 '
                   'yaw=%.6f pitch=0 raw=0,0 live=0 kind=1 shift_us=0 at_us=%.0f lx=%.4f ly=0 syaw=%.6f spitch=0 stick=%d'
                   % (n, int(t * 30), math.atan2(math.sin(yaw), math.cos(yaw)), t * 1e6, sent(t), syaw, int(t * 30)))
        n += 1
        t += 1.0 / fps + (jitter if n % 2 else -jitter)
    out.append('[X4LAN] NATIVE_GATE FOOT_LOOK tick=9 mode=sum steps=3')
    return out


class ReportTests(unittest.TestCase):
    def test_step_input_same_turn_with_and_without_still_pictures(self):
        # Three pictures per tick. The input counter and simulated eye only move once per tick.
        for spread in (False, True):
            lines = []
            for i in range(240):
                tick = i // 3
                units = min(40, max(0, tick-20))
                drawn = min(40, max(0, i/3-20)) if spread else units
                sim = min(40, max(0, tick-24))
                fields = (tick, i*1e6/60, units, math.remainder(3.1+drawn*0.004, 2*math.pi),
                          math.remainder(3.1+sim*0.004, 2*math.pi), -drawn*0.002, -sim*0.002)
                lines.append('WALK_SMOOTH_ROW pose=1 tick=%d at_us=%.0f lx=%d yaw=%.6f syaw=%.6f pitch=%.6f spitch=%.6f' % fields)
            lines.extend(['FOOT_LOOK_SCRIPT seg=1 from_tick=0 to_tick=20 sent=0,0',
                          'FOOT_LOOK_SCRIPT seg=2 from_tick=20 to_tick=60 sent=40,20 yaw_per_s=20 pitch_per_s=10',
                          'FOOT_LOOK_SCRIPT seg=3 from_tick=60 to_tick=79 sent=0,0',
                          'FOOT_LOOK_STOP mode=spread spread_pictures=120 carried=0 early=0 late=0' if spread else
                          'FOOT_LOOK_STOP mode=sum'])
            result = flr.report(lines, out=io.StringIO())
            self.assertEqual('spread_pictures=120' in result['status'], spread)
            self.assertGreater(result['evenness'][3], 60)
            self.assertAlmostEqual(result['evenness'][1], 0 if spread else 2, delta=0.01)
            self.assertEqual([s['axis'] for s in result['turns']], ['yaw', 'pitch'])
            for turn in result['turns']:
                self.assertAlmostEqual(turn['drawn'], 1.0, places=4)
                self.assertAlmostEqual(turn['simulated'], 1.0, places=4)
                self.assertGreater(turn['pictures'], 60)
                self.assertAlmostEqual(turn['still']/turn['pictures'], 0 if spread else 2/3, delta=0.02)
            self.assertEqual(flr.report(lines, t_to=3100000, out=io.StringIO())['turns'], [])  # no settled end

    def test_lag_and_gain_of_each_eye(self):
        r = flr.report(rows(0.016, 1.0, 0.150, 0.35), out=io.StringIO())
        self.assertAlmostEqual(r['yaw'][0], 16, delta=4)
        self.assertAlmostEqual(r['yaw'][1], 1.0, delta=0.03)
        self.assertAlmostEqual(r['syaw'][0], 150, delta=4)
        self.assertAlmostEqual(r['syaw'][1], 0.35, delta=0.03)
        self.assertEqual(r['status'], 'mode=sum steps=3')

    def test_evenness_of_a_steady_turn(self):
        even = flr.report(rows(0.016, 1.0, 0.1, 1.0), out=io.StringIO())['evenness']
        jerky = flr.report(rows(0.016, 1.0, 0.1, 1.0, jitter=0.003), out=io.StringIO())['evenness']
        self.assertLess(even[1], 0.02)
        self.assertGreater(even[3], 100)
        self.assertLess(jerky[3], even[3] + 50)

    def test_too_few_rows(self):
        self.assertIsNone(flr.report(['nothing'], out=io.StringIO()))


if __name__ == '__main__':
    unittest.main()
