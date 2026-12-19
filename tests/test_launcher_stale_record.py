"""A session record left behind by a capture or session whose app or PC ended mid-run (18 Dec, reports AJ..AP: one
record of 9 Dec refused every Host for 9 days with 'run x4ls clean first'). session.clear_stale: a record none of whose
processes runs any more is cleaned (its views and the record; nothing is ended) and the Host goes on; a record with a
running process refuses with a plain line. netprep.capture_recorded no longer counts a stale record. Synthetic process
tables and files; no X4 runs."""
import json
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from lockstep.launcher import netprep, proctree, session  # noqa: E402

LAUNCHER, X4, OTHER = 51001, 51002, 51003


def table(*procs):
    """A process table: this process and the given ones, (pid, created)."""
    rows = {os.getpid(): proctree.Proc(os.getpid(), 1, time.time() - 5, 'python.exe')}
    rows[OTHER] = proctree.Proc(OTHER, 1, 1.0, 'explorer.exe')   # never empty: the list was read
    for pid, created in procs:
        rows[pid] = proctree.Proc(pid, 1, created, 'x.exe')
    return rows


class StaleRecord(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.state = Path(self.temp.name) / 'x4ls'
        self.state.mkdir()
        self.record = self.state / 'session.json'
        self.logs = []
        killer = mock.patch.object(proctree, 'kill', side_effect=AssertionError('nothing may be ended'))
        ender = mock.patch.object(proctree, 'end', side_effect=AssertionError('nothing may be ended'))
        killer.start()
        ender.start()
        self.addCleanup(killer.stop)
        self.addCleanup(ender.stop)
        self.addCleanup(self.temp.cleanup)

    def write(self, data, age=600):
        self.record.write_text(json.dumps(data) if isinstance(data, dict) else data)
        at = time.time() - age
        os.utime(self.record, (at, at))
        return at

    def capture_record(self, views=()):
        return {'run': str(Path(self.temp.name) / 'runs' / 'snapshot-20261209-225241'), 'views': list(views),
                'pids': [X4], 'relay_pid': None, 'launcher': LAUNCHER}

    def test_no_record_is_nothing_to_do(self):
        self.assertIsNone(session.clear_stale(self.state, self.logs.append, table=table()))

    def test_a_record_whose_processes_all_ended_is_cleaned_and_nothing_is_ended(self):
        self.write(self.capture_record())
        done = session.clear_stale(self.state, self.logs.append, table=table())
        self.assertIn('ended session', done)
        self.assertFalse(self.record.exists())
        self.assertEqual(self.logs, [done])

    def test_a_reused_pid_is_not_the_recorded_process(self):
        at = self.write(self.capture_record())
        session.clear_stale(self.state, self.logs.append, table=table((LAUNCHER, at + 120), (X4, at + 300)))
        self.assertFalse(self.record.exists())

    def test_a_running_launcher_or_x4_refuses_plainly_and_the_record_stays(self):
        for alive in (LAUNCHER, X4):
            at = self.write(self.capture_record())
            with self.assertRaises(SystemExit) as raised:
                session.clear_stale(self.state, self.logs.append, table=table((alive, at - 30)))
            self.assertEqual(str(raised.exception), session.STILL_RUNNING)
            self.assertTrue(self.record.exists())

    def test_the_players_line_names_no_tool(self):
        self.assertNotIn('x4ls', session.STILL_RUNNING)
        self.assertNotIn('clean', session.STILL_RUNNING)

    def test_a_process_list_windows_refused_refuses(self):
        self.write(self.capture_record())
        with self.assertRaises(SystemExit):
            session.clear_stale(self.state, self.logs.append, table={})
        self.assertTrue(self.record.exists())

    def test_a_zero_filled_record_names_no_process_and_goes(self):
        self.write('\0' * 64)
        self.assertIn('unreadable', session.clear_stale(self.state, self.logs.append, table=table()))
        self.assertFalse(self.record.exists())

    def test_the_ended_sessions_views_go_and_a_held_one_does_not_keep_the_record(self):
        self.write(self.capture_record(views=[self.temp.name, str(Path(self.temp.name) / 'gone')]))
        with mock.patch.object(session.game, 'remove_view', side_effect=SystemExit('held')) as remove:
            session.clear_stale(self.state, self.logs.append, table=table())
        remove.assert_called_once_with(self.temp.name)   # the one that is there; a gone one is not asked
        self.assertFalse(self.record.exists())
        self.assertIn('stays', self.logs[0])

    def test_a_capture_goes_past_a_stale_record(self):
        """The Host's capture (new-session) with the reports' leftover record: the next check is reached."""
        self.write(self.capture_record())
        out = Path(self.temp.name) / 'out.xml.gz'
        with mock.patch.object(proctree, 'snapshot', return_value=table()), \
                mock.patch.object(session, 'x4_running', return_value=True), \
                mock.patch.dict(os.environ, {'X4LS_BESIDE': ''}):
            with self.assertRaisesRegex(SystemExit, 'X4 is running'):
                session.capture_once(out, 'x4ep1_gamestart_discover', None, None, 60, self.temp.name, self.state,
                                     self.logs.append, 1, False, None, False, None, False)
        self.assertFalse(self.record.exists())

    def test_the_background_preparation_does_not_count_a_stale_record(self):
        kit = mock.Mock(local=Path(self.temp.name))
        at = self.write(self.capture_record())
        with mock.patch.object(proctree, 'snapshot', return_value=table((X4, at - 30))):
            self.assertTrue(netprep.capture_recorded(kit))
        self.assertTrue(self.record.exists())
        with mock.patch.object(proctree, 'snapshot', return_value=table()):
            self.assertFalse(netprep.capture_recorded(kit))
        self.assertFalse(self.record.exists())


if __name__ == '__main__':
    unittest.main()
