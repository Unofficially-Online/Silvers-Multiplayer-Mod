"""Send report (src/lockstep/launcher/report.py, docs/NETPLAY.md "Problem reports"): what the collector takes, what it
takes out, the caps, the automatic queue (retry, drop, opt-out). Offline: made-up logs in a temporary folder."""
import json
import os
import sys
import tempfile
import time
import unittest
import zipfile
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher import report  # noqa: E402

PUBLIC = '203.0.113.77'      # documentation addresses are not global: the tests use made-up global ones too
PLAYER_IP = '81.2.69.142'
OTHER_IP = '81.2.69.160'
MASTER_IP = '93.184.216.34'


def write(path, text, binary=False):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    if binary:
        path.write_bytes(text)
    else:
        path.write_text(text, encoding='utf-8')
    return path


def make_local(root, runs=3):
    """A .local as a release has it: helper logs, game folders, a snapshot folder, saves and session files."""
    local = Path(root) / '.local'
    write(local / 'helper.log', 'helper ready (kit C:\\Users\\Mara\\AppData\\Local\\X4 Online)\nnetplay: request HOST\n')
    write(local / 'helper-lobby.log', 'lobby: started\n')
    for number in range(runs):
        run = local / 'runs' / f'2026120{number + 1}-120000-lobby1'
        write(run / 'launcher.log', f'run {number}: relay {MASTER_IP}:47200 player {PLAYER_IP}\n')
        write(run / 'summary.json', json.dumps({'outcome': 'played', 'first_desync': 229, 'slot': 2}))
        write(run / 'desync-status.json', json.dumps({'tick': 300, 'first_mismatch': 229}))
        write(run / 'errors.log', 'ERROR one\n')
        write(run / 'chat.log', 'tick 5  Mara (player 2): hello\n')
        write(run / 'client1' / 'engine-output.log',
              'X4 log\n[=ERROR=] NATIVE_GATE CHAT tick=5 slot=2 name=Mara text=hello%20there\n')
        write(run / 'client1' / 'x4lan-crash.txt', 'CRASH at 0x1234\n')
        write(run / 'client1' / 'save_009.xml.gz', b'\x1f\x8bSAVE', binary=True)
        write(run / 'client1' / 'installed' / 'x4_lan_lab-config.lua', 'token = "' + 'a' * 32 + '"')
        write(run / 'netplay' / 'upload' / 'session.json', '{"session": 1}')
        write(run / 'saves' / 'save_001.json', '{"save": 1}')
    write(local / 'runs' / 'snapshot-20261125-175607' / 'client1' / 'engine-output.log', 'snapshot\n')
    return local


def names(zip_path):
    with zipfile.ZipFile(zip_path) as z:
        return set(z.namelist())


def read(zip_path, name):
    with zipfile.ZipFile(zip_path) as z:
        return z.read(name).decode('utf-8')


class Collector(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.local = make_local(self.root)
        self.sources = report.Sources(local=self.local, runs=self.local / 'runs')

    def tearDown(self):
        self.tmp.cleanup()

    def scrubber(self, names_ok=False):
        return report.Scrubber(user_names=['Mara'], pc_names=['MARA-PC'], home='C:\\Users\\Mara',
                               keep_ips={MASTER_IP}, names=names_ok)

    def test_what_goes_in_and_what_stays_out(self):
        out = self.root / 'r.zip'
        manifest = report.collect(self.sources, out, {'release': 'r1', 'game': 'g1', 'slot': 2, 'kind': 'desync',
                                                      'note': 'it broke'}, self.scrubber())
        inside = names(out)
        self.assertIn('helper.log', inside)
        self.assertIn('helper-lobby.log', inside)
        newest = 'runs/20261203-120000-lobby1/'
        for name in ('launcher.log', 'summary.json', 'desync-status.json', 'errors.log', 'client1/engine-output.log',
                     'client1/x4lan-crash.txt'):
            self.assertIn(newest + name, inside)
        self.assertIn('runs/20261202-120000-lobby1/launcher.log', inside)       # the two newest game folders
        self.assertFalse(any(name.startswith('runs/20261201-') for name in inside))
        self.assertFalse(any('snapshot' in name for name in inside))
        self.assertFalse(any(name.endswith(('.xml.gz', '.lua')) for name in inside))          # no saves, no config
        self.assertFalse(any('/netplay/' in name or '/saves/' in name or '/installed/' in name for name in inside))
        self.assertNotIn(newest + 'chat.log', inside)                                         # the chat: not agreed
        meta = json.loads(read(out, 'report.json'))
        self.assertEqual((meta['release'], meta['game'], meta['slot'], meta['kind'], meta['note']),
                         ('r1', 'g1', 2, 'desync', 'it broke'))
        self.assertFalse(meta['names_included'])
        self.assertEqual(meta['runs'], ['20261203-120000-lobby1', '20261202-120000-lobby1'])
        self.assertIn({'name': newest + 'chat.log', 'why': 'the chat (names left out)'}, meta['left_out'])
        self.assertIn('2 game folders', manifest.summary())

    def test_personal_data_is_taken_out(self):
        out = self.root / 'r.zip'
        report.collect(self.sources, out, {}, self.scrubber())
        helper = read(out, 'helper.log')
        self.assertNotIn('Mara', helper)
        self.assertIn('%USERPROFILE%\\AppData\\Local\\X4 Online', helper)
        launcher = read(out, 'runs/20261203-120000-lobby1/launcher.log')
        self.assertIn(MASTER_IP, launcher)            # the master: what the session needs
        self.assertNotIn(PLAYER_IP, launcher)
        self.assertIn('player ip-1', launcher)
        x4 = read(out, 'runs/20261203-120000-lobby1/client1/engine-output.log')
        self.assertIn('NATIVE_GATE CHAT tick=5 slot=2 name=- text=-', x4)
        self.assertNotIn('hello', x4)

    def test_with_the_players_agreement_the_chat_goes_in(self):
        out = self.root / 'r.zip'
        report.collect(self.sources, out, {}, self.scrubber(names_ok=True))
        self.assertIn('runs/20261203-120000-lobby1/chat.log', names(out))
        x4 = read(out, 'runs/20261203-120000-lobby1/client1/engine-output.log')
        self.assertIn('text=hello%20there', x4)

    def test_the_scrubber(self):
        s = report.Scrubber(user_names=['mara'], pc_names=['DESKTOP-7Q2'], home='C:\\Users\\mara', keep_ips={MASTER_IP})
        text = s.apply('C:\\Users\\Mara\\x and C:/Users/mara/y and "C:\\\\Users\\\\mara\\\\z" and D:\\Users\\Bob\\w '
                       'mara on DESKTOP-7Q2; marathon stays')
        self.assertNotIn('mara', text.replace('marathon', '').lower())
        self.assertNotIn('Bob', text)
        self.assertIn('<pc>', text)
        self.assertIn('marathon', text)
        ips = s.apply(f'{PLAYER_IP} {OTHER_IP} {PLAYER_IP}:47000 192.168.1.5 10.0.0.2 127.0.0.1 {MASTER_IP} 1.2.3')
        self.assertEqual(ips, f'ip-1 ip-2 ip-1:47000 192.168.1.5 10.0.0.2 127.0.0.1 {MASTER_IP} 1.2.3')
        self.assertEqual(s.apply('from 2a00:1450:4001:82a::200e and fe80::1 at 12:34:56'),
                         'from ip6-1 and fe80::1 at 12:34:56')
        self.assertEqual(s.apply('steam 76561198012345678 mail a.b@example.org token=' + 'f' * 32),
                         'steam <steamid> mail <email> token=<token>')
        self.assertGreaterEqual(s.counts['user'], 4)
        self.assertEqual(s.counts['ip'], 4)

    def test_a_long_log_keeps_its_start_and_end(self):
        big = 'A' * (report.FILE_MAX + 3 * report.MIB) + 'THE END'
        write(self.local / 'runs' / '20261203-120000-lobby1' / 'client1' / 'engine-output.log', 'START' + big)
        out = self.root / 'r.zip'
        manifest = report.collect(self.sources, out, {}, self.scrubber())
        text = read(out, 'runs/20261203-120000-lobby1/client1/engine-output.log')
        self.assertTrue(text.startswith('START'))
        self.assertTrue(text.endswith('THE END'))
        self.assertIn('bytes of the middle are left out', text)
        self.assertLessEqual(len(text), report.FILE_MAX + 200)
        entry = next(e for e in manifest.files if e['name'].endswith('client1/engine-output.log')
                     and '20261203' in e['name'])
        self.assertTrue(entry['cut'])

    def test_the_cap(self):
        import os
        for index in range(6):   # hardly compressible logs: 6 x 2 MB do not fit a 5 MB report
            write(self.local / 'runs' / '20261203-120000-lobby1' / f'extra{index}.log', os.urandom(report.MIB).hex())
        out = self.root / 'r.zip'
        manifest = report.collect(self.sources, out, {}, self.scrubber(), cap=5 * report.MIB)
        self.assertLessEqual(out.stat().st_size, 5 * report.MIB)
        self.assertTrue(any('the report is full' in e['why'] for e in manifest.left_out))
        self.assertIn('runs/20261203-120000-lobby1/summary.json', names(out))   # the first ones are in

    def test_a_large_barrier_keeps_the_rows_around_the_first_desync(self):
        states = {str(tick): {'1': {'digest': tick, 'blob': 'x' * 500}, '2': {'digest': tick + (tick == 229)}}
                  for tick in range(6000)}
        write(self.local / 'runs' / '20261203-120000-lobby1' / 'native-barrier.json',
              json.dumps({'first_digest_mismatch': 229, 'verdict': 'diverged', 'states': states,
                          'released_at': {str(t): t for t in range(6000)}}))
        out = self.root / 'r.zip'
        report.collect(self.sources, out, {}, self.scrubber())
        data = json.loads(read(out, 'runs/20261203-120000-lobby1/native-barrier.json'))
        self.assertEqual(data['first_digest_mismatch'], 229)
        self.assertEqual(sorted(map(int, data['states'])), [226, 227, 228, 229, 230, 231, 232, 5997, 5998, 5999])
        self.assertIn('left out', data['released_at'])

    def test_the_current_game_folder_and_live_logs(self):
        current = self.local / 'runs' / '20261130-235959-hotjoin2'
        write(current / 'launcher.log', 'hot join\n')
        live = write(self.root / 'profile' / 'x4ls-c1.log', 'live X4 log\n')
        sources = report.Sources(local=self.local, runs=self.local / 'runs', current=current,
                                 live=(('client1/engine-output.log', live),))
        out = self.root / 'r.zip'
        manifest = report.collect(sources, out, {}, self.scrubber())
        self.assertEqual(manifest.runs, ['20261130-235959-hotjoin2', '20261203-120000-lobby1'])
        self.assertIn('live/client1/engine-output.log', names(out))
        self.assertIn("this game's X4 log", manifest.summary())

    def test_the_newest_census_records_of_a_running_game(self):
        profile = self.root / 'profile'
        for k, age in ((0, 30), (1, 0), (2, 400), (3, 300), (4, 200)):
            path = write(profile / f'x4lan-census-{k}.txt', f'WORLD_RECORD_1 tick={k}\n')
            stamp = time.time() - age
            os.utime(path, (stamp, stamp))
        newest = report.newest_census_records(profile)
        self.assertEqual([path.name for path in newest], ['x4lan-census-1.txt', 'x4lan-census-0.txt', 'x4lan-census-4.txt'])
        self.assertEqual(report.newest_census_records(self.root / 'nowhere'), [])
        sources = report.Sources(local=self.local, runs=self.local / 'runs',
                                 live=tuple((f'client1/{path.name}', path) for path in newest))
        out = self.root / 'r.zip'
        report.collect(sources, out, {}, self.scrubber())
        self.assertIn('live/client1/x4lan-census-1.txt', names(out))

    def test_the_note(self):
        self.assertEqual(report.clean_note('two\nlines\x00 and\ttabs'), 'two lines and tabs')
        self.assertEqual(len(report.clean_note('ä' * 200).encode('utf-8')), 150)


class FakeClient:
    """send_report of a MasterClient: answers codes, or fails as told."""
    def __init__(self, fail=None):
        self.fail = fail
        self.sent = []

    def send_report(self, path, game_id, release, slot, kind, note='', names=False, auto=False):
        if self.fail:
            raise self.fail
        self.sent.append({'path': Path(path).name, 'game': game_id, 'kind': kind, 'auto': auto, 'names': names,
                          'bytes': Path(path).read_bytes()[:2]})
        return {'code': f'R-AB{len(self.sent):02d}', 'size': Path(path).stat().st_size, 'others': [{'slot': 1}]}


class MasterError(Exception):
    def __init__(self, code, why=''):
        super().__init__(why)
        self.code = code
        self.why = why


class Sending(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.local = make_local(self.root, runs=1)
        self.sources = report.Sources(local=self.local, runs=self.local / 'runs')
        self.shown = []

    def tearDown(self):
        self.tmp.cleanup()

    def test_sent_to_the_master(self):
        client = FakeClient()
        outcome = report.make_and_send(self.sources, {'release': 'r1', 'game': 'g1', 'slot': 2, 'kind': 'manual'},
                                       master=client, log=lambda _t: None, desktop=lambda: self.root,
                                       show=self.shown.append)
        self.assertEqual((outcome.state, outcome.code), ('sent', 'R-AB01'))
        self.assertEqual(client.sent[0]['bytes'], b'PK')
        self.assertEqual(list((self.local / 'reports').glob('*.zip')), [])   # sent: not kept

    def test_without_the_master_the_zip_goes_to_the_desktop(self):
        desktop = self.root / 'Desktop'
        desktop.mkdir()
        for client in (None, FakeClient(fail=MasterError('unreachable', 'no answer'))):
            outcome = report.make_and_send(self.sources, {'kind': 'error'}, master=client, log=lambda _t: None,
                                           desktop=lambda: desktop, show=self.shown.append,
                                           errors=(MasterError, OSError))
            self.assertEqual(outcome.state, 'saved')
            self.assertTrue(Path(outcome.path).is_file())
            self.assertEqual(Path(outcome.path).parent, desktop)
            self.assertEqual(self.shown[-1], Path(outcome.path))   # Explorer shows it
            time.sleep(1.1)   # the next zip gets another name
        self.assertEqual(outcome.why, 'no answer')


class Queue(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.local = make_local(Path(self.tmp.name), runs=1)
        self.sources = report.Sources(local=self.local, runs=self.local / 'runs')
        self.logs = []

    def tearDown(self):
        self.tmp.cleanup()

    def queue(self, kind='ended'):
        return report.queue_report(self.sources, {'release': 'r1', 'game': 'g1', 'slot': 1, 'kind': kind},
                                   log=self.logs.append)

    def test_queued_then_sent_and_gone(self):
        path = self.queue('desync')
        self.assertRegex(path.name, r'^\d{8}-\d{6}-desync-\d+\.zip$')   # the time, the kind, this process
        meta = json.loads(read(path, 'report.json'))
        self.assertTrue(meta['auto'])
        self.assertFalse(meta['names_included'])   # an auto report never takes the chat
        client = FakeClient()
        sent = report.send_queue(self.local, client, log=self.logs.append)
        self.assertEqual([code for code, _ in sent], ['R-AB01'])
        self.assertEqual((client.sent[0]['kind'], client.sent[0]['auto'], client.sent[0]['names']), ('desync', True, False))
        self.assertEqual(report.queued(self.local), [])

    def test_offline_it_waits_and_is_tried_again(self):
        self.queue()
        down = FakeClient(fail=MasterError('unreachable', 'down'))
        now = time.time()
        self.assertEqual(report.send_queue(self.local, down, now=now, errors=(MasterError,), log=self.logs.append), [])
        (_, entry), = report.queued(self.local)
        self.assertEqual(entry['tries'], 1)
        self.assertAlmostEqual(entry['next_at'], now + report.RETRY_S[0], delta=1)
        up = FakeClient()
        self.assertEqual(report.send_queue(self.local, up, now=now + 10), [])            # not due yet
        self.assertEqual(len(report.send_queue(self.local, up, now=now + report.RETRY_S[0] + 1, log=self.logs.append)), 1)
        self.assertEqual(report.queued(self.local), [])

    def test_not_while_a_game_runs(self):
        self.queue()
        self.assertEqual(report.send_queue(self.local, FakeClient(), may_send=lambda: False), [])
        self.assertEqual(len(report.queued(self.local)), 1)

    def test_dropped_after_a_week_or_when_refused_for_good(self):
        self.queue()
        report.send_queue(self.local, None, now=time.time() + report.QUEUE_KEEP_S + 5, log=self.logs.append)
        self.assertEqual(report.queued(self.local), [])
        self.assertTrue(any('older than 7 days' in line for line in self.logs))
        self.queue()
        report.send_queue(self.local, FakeClient(fail=MasterError('too_large', 'big')), errors=(MasterError,),
                          log=self.logs.append)
        self.assertEqual(report.queued(self.local), [])

    def test_a_report_being_made_is_not_in_the_queue(self):
        # run ar3 (3 Dec): two lobbies of one PC each dropped the other's game-end report while it was collected (a .zip
        # without its .json); now it is <name>.making until its .json is written
        seen = []
        real = report.collect

        def collect(sources, out_zip, meta, scrubber, **kw):
            seen.append((Path(out_zip).suffix, report.queued(self.local),
                         report.send_queue(self.local, FakeClient(), log=self.logs.append)))
            return real(sources, out_zip, meta, scrubber, **kw)
        with mock.patch.object(report, 'collect', collect):
            path = self.queue()
        self.assertEqual(seen, [('.making', [], [])])
        self.assertFalse(any('dropped' in line for line in self.logs))
        (queued_path, entry), = report.queued(self.local)
        self.assertEqual((queued_path, entry['meta']['kind']), (path, 'ended'))
        self.assertFalse(path.with_suffix(report.MAKING).exists())

    def test_a_failed_collect_leaves_nothing(self):
        with mock.patch.object(report, 'collect', side_effect=OSError('disk full')):
            with self.assertRaises(OSError):
                self.queue()
        self.assertEqual(sorted(p.name for p in report.queue_folder(self.local).iterdir()), [])

    def test_a_zip_without_its_description_waits_then_goes(self):
        folder = report.queue_folder(self.local)
        folder.mkdir(parents=True)
        orphan = folder / '20261203-171045-ended-1.zip'
        orphan.write_bytes(b'PK\x05\x06' + bytes(18))
        report.send_queue(self.local, FakeClient(), log=self.logs.append)
        self.assertTrue(orphan.exists())                                    # an older writer may be at work
        report.send_queue(self.local, FakeClient(), now=time.time() + report.MAKING_GRACE_S + 5, log=self.logs.append)
        self.assertFalse(orphan.exists())
        self.assertTrue(any('no description' in line for line in self.logs))
        making = folder / '20261203-171046-ended-1.making'
        making.write_bytes(b'')
        report.queued(self.local)
        self.assertTrue(making.exists())
        report.queued(self.local, now=time.time() + report.MAKING_STALE_S + 5)   # its process died
        self.assertFalse(making.exists())

    def test_another_process_sending_it_holds_it(self):
        path = self.queue()
        claim = path.with_suffix('.sending')
        path.rename(claim)
        self.assertEqual(report.queued(self.local), [])
        self.assertEqual(len(report.queued(self.local, now=time.time() + report.CLAIM_STALE_S + 5)), 1)   # it died

    def test_settings_default_on(self):
        # developer sending on by default again (0.27.0); problem data to the host (hostreports.py) on unless turned off
        self.assertEqual(report.load_settings(self.local), {'auto': True, 'notice_release': '', 'last': None,
                                                            'host': True})
        self.assertFalse((self.local / report.SETTINGS).exists())   # nothing written without a file
        report.save_settings(self.local, {'auto': True, 'notice_release': 'r1', 'last': None})
        self.assertTrue(report.load_settings(self.local)['auto'])
        self.assertEqual(json.loads((self.local / report.SETTINGS).read_text(encoding='utf-8')),
                         {'version': report.SETTINGS_VERSION, 'send': True, 'notice_release': 'r1', 'last': None,
                          'host': True})
        report.save_settings(self.local, {'auto': True, 'notice_release': 'r1', 'last': None, 'host': False})
        self.assertFalse(report.load_settings(self.local)['host'])
        report.save_settings(self.local, {'auto': False, 'notice_release': 'r1', 'last': None})
        self.assertFalse(report.load_settings(self.local)['auto'])   # an off at the new version is kept
        self.assertFalse(report.load_settings(self.local)['auto'])   # and stays so at every later start

    def test_settings_an_older_file_is_on_once_and_written_at_the_new_version(self):
        # 0.26.5.x wrote 'send': false at every save (its default as well as a click): on for everyone at the update
        old = {'send': False, 'notice_release': 'x', 'last': {'code': 'R-AB01'}, 'host': False}
        (self.local / report.SETTINGS).write_text(json.dumps(old), encoding='utf-8')
        settings = report.load_settings(self.local)
        self.assertTrue(settings['auto'])
        self.assertEqual((settings['notice_release'], settings['last'], settings['host']), ('x', {'code': 'R-AB01'}, False))
        self.assertEqual(json.loads((self.local / report.SETTINGS).read_text(encoding='utf-8')),
                         {'version': report.SETTINGS_VERSION, 'send': True, 'notice_release': 'x',
                          'last': {'code': 'R-AB01'}, 'host': False})
        # releases before 0.26.5.1 wrote 'auto': true: on, and the old key is dropped
        (self.local / report.SETTINGS).write_text(json.dumps({'auto': True, 'notice_release': 'x', 'last': None}),
                                                  encoding='utf-8')
        self.assertTrue(report.load_settings(self.local)['auto'])
        self.assertNotIn('auto', json.loads((self.local / report.SETTINGS).read_text(encoding='utf-8')))
        for version in (1, True, '2', None):   # below the new version, or no number: an older file
            (self.local / report.SETTINGS).write_text(json.dumps({'version': version, 'send': False}), encoding='utf-8')
            self.assertTrue(report.load_settings(self.local)['auto'], version)
        (self.local / report.SETTINGS).write_text(json.dumps({'version': report.SETTINGS_VERSION, 'send': 'yes'}),
                                                  encoding='utf-8')
        self.assertFalse(report.load_settings(self.local)['auto'])   # at the new version only true itself is on

    def test_settings_a_rig_launcher_writes_the_players_value(self):
        # X4MP_AUTO_REPORTS=0 turns 'auto' off in memory only (netplay start_auto_reports): saved_auto goes to the file
        report.save_settings(self.local, {'auto': False, 'saved_auto': True, 'notice_release': 'r1', 'last': None})
        self.assertTrue(report.load_settings(self.local)['auto'])
        report.save_settings(self.local, {'auto': False, 'saved_auto': False})
        self.assertFalse(report.load_settings(self.local)['auto'])

    def test_what_a_game_end_was(self):
        run = self.local / 'runs' / '20261201-120000-lobby1'
        self.assertEqual(report.game_end_kind({'outcome': 'played'}, run), 'crash')   # its client wrote a crash note
        note = run / 'client1' / 'x4lan-crash.txt'
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'crash')   # a CRASH line
        handled = ('[X4LAN] NATIVE_GATE CRASH_FIRST_CHANCE_GATE tick=12636 code=c0000005 at=x4lan_gate_64.dll+41d5fc\r\n'
                   '[X4LAN] NATIVE_GATE CRASH_FIRST_CHANCE_GATE tick=12636 code=c0000005 at=x4lan_gate_64.dll+41d5fc\r\n')
        note.write_text(handled, encoding='utf-8')
        # first-chance lines only (handled), X4 ended with 0: the game simply ended
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'ended')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}, 'first_desync': 12}, run), 'desync')
        # the step watch's lines (a frame X4 held 2 s or longer; its stacks may name Lua) beside an exit of 0: no crash either
        note.write_text(handled+'[X4LAN] NATIVE_GATE STEP_HANG tick=8161 ms=2010 sample=1 at=2026-12-04T11:32:05.123Z where=frame '
                        'main=ntdll.dll+9d4f4>9ecbd7 frame=lua51_64.dll+4c3b0\r\n[X4LAN] NATIVE_GATE STEP_HANG_END tick=8161 ms=2260 '
                        'samples=1 at=2026-12-04T11:32:05.373Z ended=gate\r\n', encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'ended')
        # what the gate did at the quit's world teardown, beside an exit of 0: no crash; with an exception exit: a crash
        note.write_text(handled+'[X4LAN] NATIVE_GATE EXIT_NOTE what=pass_given tick=1552 gives=1 waited_ms=31 stride=2 result=0\r\n'
                        '[X4LAN] NATIVE_GATE EXIT_NOTE what=player_gone tick=1552 site=727533 objects=3 skipped=1 thread=4242\r\n',
                        encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'ended')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 3221225477}}, run), 'crash')
        # the gate's filter put back at the session's UI reload (every session has this line), beside an exit of 0: no crash
        note.write_text('[X4LAN] NATIVE_GATE CRASH_FILTER tick=0 replaced_by=x4 teardown=0\r\n' + handled, encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'ended')
        note.write_text(handled, encoding='utf-8')
        # the same lines with an exception exit (or none known) are a crash
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 3221225477}}, run), 'crash')
        self.assertEqual(report.game_end_kind({'outcome': 'played'}, run), 'crash')
        note.write_text('[X4LAN] NATIVE_GATE CRASH_FIRST_CHANCE_OUTSIDE tick=8982 code=c0000005 at=lua51_64.dll+4c3b0\r\n', encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 3221225477}}, run), 'crash')
        note.unlink()
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'first_desync': 12}, run), 'desync')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'stopped': {'client1': 104}}, run), 'stop')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'stopped': {'client1': 'left'}}, run), 'ended')
        self.assertEqual(report.game_end_kind({'outcome': 'failed'}, run), 'error')

    def test_normal_ends_with_teardown_samples_or_a_closed_x4_are_no_crash(self):
        """8 Dec, hlm1 through the real master: the host quit with 0 after the host-left save, its crash note held
        TEARDOWN_SAMPLE lines (the step watch's stacks while X4 tore its world down) beside EXIT_NOTE lines; the joiner's
        session ended on its page (host_left) and its launcher closed its X4, so no exit was known. Both ends were
        reported as crashes."""
        run = self.local / 'runs' / '20261208-003611-lobby1'
        host = run / 'client1' / 'x4lan-crash.txt'
        host.parent.mkdir(parents=True, exist_ok=True)
        host.write_text('[X4LAN] NATIVE_GATE CRASH_FILTER tick=0 replaced_by=x4 teardown=0\r\n'
                        '[X4LAN] NATIVE_GATE EXIT_NOTE what=left tick=3045 state=3 world=whole\r\n'
                        '[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=1 ms=0 at=2026-12-08T05:41:35.142Z flag=1 active=0 '
                        'main=KERNELBASE.dll+c1be3>12ae89b>12adb28 frame=fef4ed>b34b6e>b2f402\r\n'
                        '[X4LAN] NATIVE_GATE EXIT_NOTE what=player_gone tick=3045 site=727533 objects=3 skipped=1 thread=4242\r\n'
                        '[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=2 ms=250 at=2026-12-08T05:41:35.392Z flag=1 active=0 '
                        'main=ntdll.dll+9d4f4>12ae89b frame=fef4ed\r\n'
                        '[X4LAN] NATIVE_GATE EXIT_NOTE what=process_exit tick=3045\r\n', encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'ended')
        # the same samples beside an exception exit: a crash
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 3221225477}}, run), 'crash')
        # a line of another kind beside them: a crash
        host.write_text(host.read_text(encoding='utf-8') + '[X4LAN] NATIVE_GATE CRASH tick=3045 code=c0000005\r\n',
                        encoding='utf-8')
        self.assertEqual(report.game_end_kind({'outcome': 'played', 'exited': {'client1': 0}}, run), 'crash')
        run = self.local / 'runs' / '20261208-003750-lobby2'
        joiner = run / 'client2' / 'x4lan-crash.txt'
        joiner.parent.mkdir(parents=True, exist_ok=True)
        joiner.write_text('[X4LAN] NATIVE_GATE CRASH_FILTER tick=0 replaced_by=x4 teardown=0\r\n'
                          '[X4LAN] NATIVE_GATE STEP_HANG tick=3162 ms=2102 sample=1 at=2026-12-08T05:41:39.582Z where=gate '
                          'loading=0 teardown=0 held=3\r\n'
                          '[X4LAN] NATIVE_GATE STEP_HANG_END tick=3162 ms=2900 samples=1 at=2026-12-08T05:41:40.679Z '
                          'ended=stopped\r\n', encoding='utf-8')
        ended = {'outcome': 'played', 'session_ended': {'client2': 'host_left'}, 'stopped': {'client2': 'host_left'},
                 'exited': {}}
        self.assertNotEqual(report.game_end_kind(ended, run), 'crash')
        self.assertFalse(report.crash_noted(ended, run))
        # no exit known and no session end on its page: X4 went away by itself, a crash
        self.assertTrue(report.crash_noted({'outcome': 'played', 'exited': {}}, run))
        # its session ended, but X4 then ended with an exception: a crash
        self.assertTrue(report.crash_noted(dict(ended, exited={'client2': 3221225477}), run))

    def test_teardown_samples_keep_the_actual_game_end(self):
        run = self.local / 'runs' / '20261201-120000-lobby1'
        note = run / 'client1' / 'x4lan-crash.txt'
        rows = ('[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=27 ms=6750 flag=0 active=0 main=x4 frame=x4\r\n'
                '[X4LAN] NATIVE_GATE EXIT_NOTE what=process_exit exit_code=0 teardown=1 filter=none\r\n')
        note.write_text(rows, encoding='utf-8')
        result = {'outcome': 'played', 'exited': {'client1': 0}}
        self.assertEqual(report.game_end_kind(result, run), 'ended')
        self.assertEqual(report.game_end_kind(dict(result, first_desync=1), run), 'desync')
        self.assertEqual(report.game_end_kind(dict(result, stopped={'client1': 164}), run), 'stop')
        self.assertEqual(report.game_end_kind({'exited': {'client1': 574}}, run), 'crash')
        self.assertEqual(report.game_end_kind({}, run), 'crash')
        note.write_text(rows + '[X4LAN] NATIVE_GATE CRASH code=c0000005\r\n', encoding='utf-8')
        self.assertEqual(report.game_end_kind(result, run), 'crash')

    def test_the_game_of_a_report_is_remembered(self):
        report.remember_game(self.local, 'abcdef0123456789', 2, 3, 'join')
        self.assertEqual(report.recent_game(self.local)['slot'], 2)
        self.assertIsNone(report.recent_game(self.local, now=time.time() + report.LAST_GAME_S + 5))


if __name__ == '__main__':
    unittest.main()
