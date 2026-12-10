"""tools/dev/render_clock_replay.py: the display clock's replay model (lockstep_render_display.h 'gap' and 'best').

A model, not the game: it is fitted to the RENDER_PACE windows of a fight at 20 steps a second (gap: judder about 0.1 steps
rms, drawn speed p10/p90 about 0.67/1.27) and says what the other clocks would have drawn on the same presents."""
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools' / 'dev'))
import render_clock_replay as replay  # noqa: E402


def run(clock, steps=4000, seed=5, **kw):
    params = replay.Params(**kw)
    result = replay.pace(replay.simulate(params, steps, seed, clock), params.tick_ms)
    return result, replay.simulate.last_clock


class ReplayTests(unittest.TestCase):
    def test_gap_reproduces_the_fight(self):
        r, _ = run('gap')
        self.assertTrue(0.08 < r['judder'] < 0.14, r)
        self.assertTrue(0.6 < r['speed'][0] < 0.8 and 1.2 < r['speed'][2] < 1.45, r)
        self.assertTrue(0.25 < r['interval'] < 0.35, r)

    def test_best_halves_the_judder_there(self):
        gap, _ = run('gap')
        best, clock = run('best')
        self.assertLess(best['judder'], 0.6 * gap['judder'])
        self.assertGreater(best['speed'][0], gap['speed'][0])
        self.assertLess(best['speed'][2], gap['speed'][2])
        self.assertEqual(clock.pick, 'steady')
        self.assertLessEqual(clock.switches, 2)

    def test_best_keeps_gap_when_the_estimates_are_poor(self):
        # steps whose pictures come evenly, slot 10's estimates 6 ms off at random: the steady clock would judder, gap does not
        gap, _ = run('gap', busy_sd=1.0, est_noise_ms=6.0, permit_late_p=0.0)
        steady, _ = run('steady+late', busy_sd=1.0, est_noise_ms=6.0, permit_late_p=0.0)
        best, clock = run('best', busy_sd=1.0, est_noise_ms=6.0, permit_late_p=0.0)
        self.assertGreater(steady['judder'], 2 * gap['judder'])
        self.assertEqual(clock.pick, 'gap')
        self.assertEqual(clock.switches, 0)
        self.assertAlmostEqual(best['judder'], gap['judder'], places=6)

    def test_the_scene_in_pixels(self):
        # a drawn-time error of 0.1 step at 20 steps a second while the own ship turns at full yaw: about 6 px of the whole scene
        self.assertAlmostEqual(replay.scene_px(0.1, 50.0), 0.1 * 0.05 * 0.87 * 1370.0)


if __name__ == '__main__':
    unittest.main()
