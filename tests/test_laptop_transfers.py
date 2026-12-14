"""Synthetic connection failures and transfers, with no network or configured machine."""
import contextlib
import io
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'dev'))
with mock.patch.dict(os.environ, X4MP_LAPTOP_HOST='synthetic'):
    import laptop_run as runner


class RefusedConnection(unittest.TestCase):
    def invoke(self, outcomes):
        waits = []
        with mock.patch.object(runner.subprocess, 'run', side_effect=outcomes) as run:
            with contextlib.redirect_stdout(io.StringIO()):
                result = runner.run_ssh(['ssh', 'synthetic'], timeout=20, wait=waits.append)
        self.assertTrue(all(call.kwargs['timeout'] == 120 for call in run.call_args_list))
        return result, waits, run.call_count

    def test_only_preconnection_refusals_are_retried(self):
        retry = mock.Mock(returncode=255, stderr=b'Connection refused')
        done = mock.Mock(returncode=0, stderr=b'')
        self.assertEqual(self.invoke([retry, done]), (done, [300], 2))
        for code, message in ((1, b'Connection refused'), (255, b'Permission denied')):
            failure = mock.Mock(returncode=code, stderr=message)
            self.assertEqual(self.invoke([failure]), (failure, [], 1))

    def test_retries_are_bounded(self):
        retry = mock.Mock(returncode=255, stderr=b'Connection reset')
        self.assertEqual(self.invoke([retry] * 4), (retry, [300, 300, 300], 4))

class PackedFetch(unittest.TestCase):
    def setUp(self):
        self.job = object.__new__(runner.Laptop)
        self.job.r = mock.Mock()
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.target = Path(tmp.name) / 'sample'
        self.target.mkdir()

    def test_empty_and_oversized_fetches(self):
        self.assertTrue(self.job.fetch_packed('sample', self.target, []))
        self.job.r.ps.assert_not_called()
        self.job.r.ps.return_value = '@@SIZE 104857601'
        with mock.patch.object(runner, 'log'):
            self.assertFalse(self.job.fetch_packed('sample', self.target, ['large.txt']))
        self.job.r.get.assert_not_called()
        self.assertIn('Remove-Item', self.job.r.ps.call_args.args[0])

    def test_synthetic_archive_is_unpacked_and_removed(self):
        def receive(remote, local):
            with tarfile.open(local, 'w:gz') as archive:
                info = tarfile.TarInfo('client/large.txt')
                info.size = 4
                archive.addfile(info, io.BytesIO(b'test'))

        self.job.r.ps.return_value = '@@SIZE 150'
        self.job.r.get.side_effect = receive
        self.assertTrue(self.job.fetch_packed('sample', self.target, ['client/large.txt']))
        self.assertEqual((self.target / 'client/large.txt').read_bytes(), b'test')
        self.assertFalse((self.target.parent / 'sample.big.tgz').exists())
        self.assertIn('Remove-Item', self.job.r.ps.call_args.args[0])
