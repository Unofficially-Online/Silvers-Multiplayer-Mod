"""tools/dev/fetch_reports.py: the index's filters, a report fetched over (a fake) ssh and unpacked safely, a game id's
reports with the relay files of that game, and the one-screen summary. Made-up reports only."""
import importlib.util
import io
import json
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('fetch_reports', ROOT / 'tools/dev/fetch_reports.py')
fetch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fetch)

GAME = '0123456789abcdef'
ROWS = [
    {'code': 'R-AAAA', 'date': '2026-12-01', 'game': GAME, 'release': 'r1', 'slot': 1, 'kind': 'desync', 'auto': True,
     'size': 2048},
    {'code': 'R-BBBB', 'date': '2026-12-01', 'game': GAME, 'release': 'r1', 'slot': 2, 'kind': 'manual', 'auto': False,
     'note': 'froze', 'size': 1024},
    {'code': 'G-' + GAME, 'date': '2026-12-01', 'game': GAME, 'release': 'r1', 'slot': 0, 'kind': 'relay', 'auto': True,
     'desync': True, 'first_mismatch': 1, 'step': 229, 'size': 512},
    {'code': 'R-CCCC', 'date': '2026-12-02', 'game': '', 'release': 'r2', 'slot': 0, 'kind': 'error', 'auto': True,
     'size': 10},
]


def report_zip():
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, 'w') as z:
        z.writestr('report.json', json.dumps({'release': 'r1', 'game': GAME, 'slot': 1, 'scrubbed': {'ip': 2}}))
        z.writestr('runs/20261201-120000-lobby1/summary.json', json.dumps(
            {'outcome': 'played', 'slot': 1, 'mode': 'relay', 'tick': 300, 'first_desync': 1, 'desync_ticks': 229,
             'stopped': {'client1': 104}}))
        z.writestr('runs/20261201-120000-lobby1/errors.log', 'ERROR first\nERROR second\n')
        z.writestr('runs/20261201-120000-lobby1/client1/engine-output.log', 'x\n[X4LAN] SESSION_ENDED slot=p1 cause=stop\n')
        z.writestr('../evil.txt', 'outside')
    return buffer.getvalue()


def folder_tar(code, files):
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode='w') as tar:
        for name, data in files.items():
            info = tarfile.TarInfo(f'{code}/{name}')
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
        info = tarfile.TarInfo('../escape.txt')
        info.size = 1
        tar.addfile(info, io.BytesIO(b'x'))
    return buffer.getvalue()


class FakeSsh:
    def __init__(self):
        self.commands = []

    def __call__(self, argv, capture_output=True):
        command = argv[-1]
        self.commands.append(command)
        if command.startswith('cat '):
            out = ''.join(json.dumps(row) + '\n' for row in ROWS).encode() + b'not json\n'
        elif ' -cf - R-AAAA' in command:
            out = folder_tar('R-AAAA', {'report.zip': report_zip(), 'meta.json': json.dumps(ROWS[0]).encode()})
        elif ' -cf - R-BBBB' in command:
            out = folder_tar('R-BBBB', {'report.zip': report_zip(), 'meta.json': json.dumps(ROWS[1]).encode()})
        elif f' -cf - G-{GAME}' in command:
            barrier = {'first_digest_mismatch': 1, 'states': {'1': {'1': {'digest': 'aa', 'world': 5, 'blob': 'x'},
                                                                    '2': {'digest': 'bb', 'world': 5, 'blob': 'y'}}}}
            out = folder_tar(f'G-{GAME}', {'meta.json': json.dumps(ROWS[2]).encode(),
                                           'native-barrier.json': json.dumps(barrier).encode(),
                                           'desync-status.json': json.dumps({'tick': 229, 'desync': True,
                                                                             'first_mismatch': 1}).encode()})
        else:
            return subprocess.CompletedProcess(argv, 1, b'', b'no such file')
        return subprocess.CompletedProcess(argv, 0, out, b'')


class FetchReports(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.out = []
        self.ssh = FakeSsh()

    def tearDown(self):
        self.tmp.cleanup()

    def main(self, *args):
        return fetch.main(['--ssh', 'admin@master.invalid', '--out', self.tmp.name, *args], run=self.ssh,
                          out=self.out.append)

    def test_the_filters(self):
        self.assertEqual([r['code'] for r in fetch.matching(ROWS, desyncs=True)], ['R-AAAA', 'G-' + GAME])
        self.assertEqual([r['code'] for r in fetch.matching(ROWS, auto=False)], ['R-BBBB'])
        self.assertEqual([r['code'] for r in fetch.matching(ROWS, date='2026-12-02')], ['R-CCCC'])
        self.assertEqual([r['code'] for r in fetch.matching(ROWS, release='r1', auto=True)], ['R-AAAA', 'G-' + GAME])
        self.main('list', '--desyncs')
        self.assertEqual(self.out[-1], '2 of 4 rows')
        self.assertIn('step 229, desync True, first 1', self.out[1])

    def test_get_by_code_unpacks_safely_and_sums_up(self):
        self.assertEqual(self.main('get', 'r-aaaa'), 0)
        folder = Path(self.tmp.name) / 'R-AAAA'
        self.assertTrue((folder / 'files' / 'runs' / '20261201-120000-lobby1' / 'summary.json').is_file())
        self.assertFalse((Path(self.tmp.name) / 'evil.txt').exists())
        self.assertFalse((Path(self.tmp.name).parent / 'escape.txt').exists())
        text = '\n'.join(self.out)
        for expected in ('== R-AAAA  desync (auto)', f'game {GAME}  slot 1', 'taken out: ip 2',
                         'first desync 1, desync ticks 229', "stops: {'client1': 104}", 'ERROR first',
                         'stop: client1/engine-output.log: SESSION_ENDED slot=p1 cause=stop'):
            self.assertIn(expected, text)

    def test_a_game_id_brings_every_report_and_the_relay_files(self):
        self.assertEqual(self.main('game', GAME), 0)
        text = '\n'.join(self.out)
        self.assertIn(f'game {GAME}: 3 report(s) and relay files', text)
        self.assertIn('native-barrier.json: first digest mismatch 1: ', text)
        self.assertIn('  digest: 1=aa 2=bb', text)
        self.assertNotIn('world:', text)                     # equal parts are not listed
        self.assertIn('desync-status.json: tick 229, desync True, first 1', text)
        self.assertTrue((Path(self.tmp.name) / f'G-{GAME}' / 'native-barrier.json').is_file())

    def test_ssh_is_needed(self):
        with self.assertRaises(SystemExit):
            fetch.main(['--ssh', '', 'list'], run=self.ssh, out=self.out.append)


if __name__ == '__main__':
    unittest.main()
