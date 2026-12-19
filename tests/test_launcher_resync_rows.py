"""rejoin's resync timetable rows ('resync: <step> <ms>', resync-time 18 Dec): fake clocks, no X4."""
import os
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from lockstep.launcher import rejoin  # noqa: E402


class Rows(unittest.TestCase):
    def setUp(self):
        rejoin.RESYNC_T0[0] = None
        rejoin.RESYNC_SEEN.clear()
        self.addCleanup(lambda: rejoin.RESYNC_T0.__setitem__(0, None))
        env = mock.patch.dict(os.environ, {}, clear=False)
        env.start()
        self.addCleanup(env.stop)
        os.environ.pop(rejoin.RESYNC_ROWS_SWITCH, None)

    def test_rows_from_the_press_to_the_first_step(self):
        lines, now = [], [100.0]
        clock = lambda: now[0]  # noqa: E731
        rejoin.resync_step(lines.append, 'load_step', clock=clock)   # no resync running: nothing
        self.assertEqual(lines, [])
        rejoin.resync_begin(clock=clock)
        rejoin.resync_step(lines.append, 'pressed', clock=clock)
        now[0] = 112.25
        rejoin.resync_step(lines.append, 'saving', clock=clock)
        rejoin.resync_step(lines.append, 'saving', clock=clock)       # each step once
        now[0] = 140.0
        rejoin.resync_begin(clock=clock)                              # a second mark of the same resync: kept
        rejoin.resync_step(lines.append, 'start_menu', clock=clock)
        now[0] = 175.5
        rejoin.resync_step(lines.append, 'load_step', clock=clock, end=True)
        rejoin.resync_step(lines.append, 'after', clock=clock)        # closed: nothing
        self.assertEqual(lines, ['resync: pressed 0', 'resync: saving 12250', 'resync: start_menu 40000',
                                 'resync: load_step 75500'])

    def test_switch_off_writes_nothing_and_the_watch_marks_start_it(self):
        os.environ[rejoin.RESYNC_ROWS_SWITCH] = '0'
        lines = []
        rejoin.resync_begin(clock=lambda: 1.0)
        rejoin.resync_step(lines.append, 'pressed', clock=lambda: 1.0)
        self.assertEqual(lines, [])
        os.environ.pop(rejoin.RESYNC_ROWS_SWITCH)
        rejoin.RESYNC_T0[0] = None
        watch = rejoin.Watch('join', '.', 0, log=lines.append)
        watch.mark('desync')                    # a split alone starts no timetable
        self.assertIsNone(rejoin.RESYNC_T0[0])
        watch.mark('ended')                     # the joiner hears of the resync
        self.assertIsNotNone(rejoin.RESYNC_T0[0])
        self.assertEqual(lines, ['resync: ended 0'])

    def test_the_host_and_joiner_steps_write_through_the_same_timetable(self):
        from lockstep.launcher import nethost, netjoin
        lines, now = [], [10.0]
        with mock.patch.object(rejoin.time, 'monotonic', lambda: now[0]):
            nethost.resync_row(lines.append, 'fingerprint')   # no resync running: nothing
            rejoin.resync_begin()
            now[0] = 31.5
            nethost.resync_row(lines.append, 'fingerprint')
            now[0] = 40.0
            netjoin.resync_row(lines.append, 'overlay')
            nethost.resync_row(lines.append, 'all_ready')
            nethost.resync_row(lines.append, 'all_ready')     # a poll loop's step: once
        self.assertEqual(lines, ['resync: fingerprint 21500', 'resync: overlay 30000', 'resync: all_ready 30000'])


if __name__ == '__main__':
    unittest.main()
