"""tools/dev/walk_smooth_screen.py: WALK_SMOOTH_ROW lines replayed onto the display's refresh grid (synthetic rows)."""
import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools' / 'dev'))
import walk_smooth_screen as wss  # noqa: E402


def rows_text(intervals, speed=4.0, stop_at=None, refresh=60, kind_shift=None):
    """Pictures with the given present intervals (ms), two a step, the eye walking along x at speed m/s (standing from
    stop_at on), both clocks at the real time."""
    lines = [f'[X4LAN] NATIVE_GATE RENDER_FRAMES tick=1 fps=240 eff_fps=60 refresh={refresh} focused=1']
    t = x = 0.0
    tick = 1000
    for k, i in enumerate(intervals):
        if k and k % 2 == 0:
            tick += 1
        t += i if k else 0.0
        if k and (stop_at is None or k < stop_at):
            x += speed * i / 1000.0
        d = 1000 + t / (1000 / 30)
        kind, shift = (2, kind_shift) if kind_shift and k % 2 else (0, 0)
        lines.append(f'[X4LAN] NATIVE_GATE WALK_SMOOTH_ROW seq={k} tick={tick} interval_ms={i if k else 0:.2f} d={d:.4f} e={d:.4f} '
                     f'pick=1 pose=1 x={x:.4f} y=0.0000 z=0.0000 yaw=0.00000 pitch=0.00000 raw=0,0 live=0 kind={kind} shift_us={shift}')
    return lines


class ScreenTests(unittest.TestCase):
    def test_even_pictures_one_a_refresh(self):
        rows, refresh = wss.parse(rows_text([1000 / 60] * 600))
        r = wss.analyse(rows, refresh)
        self.assertEqual(r['refresh_hz'], 60)
        self.assertAlmostEqual(r['step_period_ms'], 1000 / 30, delta=0.2)
        self.assertLess(r['repeats'], 0.01)
        self.assertLess(r['never'], 0.01)
        self.assertLess(r['judder_perfect'], 0.02)
        self.assertEqual(r['walk']['stalls'], 0)
        self.assertLess(r['walk']['rms'], 0.01)

    def test_the_wa1_cadence_repeats_and_skips(self):
        # 13 / 21 ms: the two pictures of a step as wa1 presented them
        rows, refresh = wss.parse(rows_text([13.0, 20.3] * 300))
        r = wss.analyse(rows, refresh)
        self.assertGreater(r['repeats'], 0.05)
        self.assertGreater(r['never'], 0.05)
        self.assertGreater(r['judder_perfect'], 0.1)
        even, _ = wss.parse(rows_text([16.65, 16.65] * 300))
        self.assertLess(wss.analyse(even, 60)['judder_perfect'], 0.5 * r['judder_perfect'])

    def test_a_stop_is_no_stall_and_holds_are_counted(self):
        rows, refresh = wss.parse(rows_text([1000 / 60] * 400, stop_at=200, kind_shift=2500))
        r = wss.analyse(rows, refresh)
        self.assertEqual(r['walk']['stalls'], 0)
        self.assertEqual(r['walk']['jumps'], 0)
        self.assertGreater(r['walk']['n'], 150)
        self.assertEqual(r['holds'][0], 200)
        self.assertAlmostEqual(r['holds'][1], 2.5)

    def test_window_and_cli(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / 'engine-output.log'
            path.write_text('\n'.join(rows_text([1000 / 60] * 200)) + '\n', encoding='utf-8')
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(wss.main([str(path), '--from', '1020', '--to', '1080']), 0)
                path.write_text('nothing\n', encoding='utf-8')
                self.assertEqual(wss.main([str(path)]), 1)
            self.assertIn('a 60 Hz screen', out.getvalue())
            self.assertIn('no WALK_SMOOTH_ROW pictures', out.getvalue())
        rows, refresh = wss.parse(rows_text([1000 / 60] * 200))
        self.assertLess(wss.analyse(rows, refresh, 1020, 1060)['pictures'], 100)


if __name__ == '__main__':
    unittest.main()
