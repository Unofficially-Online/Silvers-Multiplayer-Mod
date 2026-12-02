"""Send report in the launcher's flow (netplay.Flow, docs/NETPLAY.md "Problem reports"): the page's REPORT, COPYREPORT,
AUTOREPORT and REPORTNOTICE requests, the state the page draws (report, reports_others, trouble, report_auto,
report_last), the game a report links to, automatic reports after a game (on by default, opt-out, never during play,
offline retry). A fake master and a fake backend; the logs are made up in a temporary folder."""
import json
import sys
import tempfile
import threading
import time
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import netplay, report  # noqa: E402
from test_report import make_local  # noqa: E402

RELEASE = 'aaaaaaaaaaaa-bbbbbbbbbbbb'
GAME = '0123456789abcdef'


class MasterError(Exception):
    def __init__(self, code, why='', status=0):
        super().__init__(why)
        self.code = code
        self.why = why
        self.status = status


class Master:
    """The master's report API as the flow uses it."""
    def __init__(self):
        self.up = True
        self.sent = []
        self.reports = []
        self.lock = threading.Lock()

    def module(self):
        master = self

        class Client:
            def __init__(self, base_url, timeout=10):
                pass

            def health(self):
                if not master.up:
                    raise MasterError('unreachable', 'no answer')
                return {'version': 1}

            def send_report(self, path, game_id, release, slot, kind, note='', names=False, auto=False):
                if not master.up:
                    raise MasterError('unreachable', 'no answer')
                with master.lock:
                    master.sent.append({'game': game_id, 'slot': slot, 'kind': kind, 'note': note, 'names': names,
                                        'auto': auto, 'release': release})
                    return {'code': f'R-AB{len(master.sent):02d}', 'size': Path(path).stat().st_size, 'others': []}

            def game_reports(self, game_id):
                return list(master.reports) if game_id == GAME else []
        return types.SimpleNamespace(MasterClient=Client, MasterError=MasterError)


class Backend(netplay.Backend):
    def __init__(self, local):
        self.local = local
        self.clipboard = None
        self.busy = False

    def clipboard_set(self, text):
        self.clipboard = text

    def report_sources(self):
        return report.Sources(local=self.local, runs=self.local / 'runs')

    def playing(self):
        return self.busy

    def work_folder(self):
        return self.local


def wait_for(predicate, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        if predicate():
            return True
        time.sleep(0.02)
    return False


class FlowReports(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.local = make_local(self.root, runs=2)
        self.master = Master()
        self.logs = []
        patcher = mock.patch.object(report, 'desktop_folder', lambda: self.root)
        patcher.start()
        self.addCleanup(patcher.stop)
        shown = mock.patch.object(report, 'show_in_explorer', lambda path: None)
        shown.start()
        self.addCleanup(shown.stop)
        mock.patch.object(netplay.Flow, 'REPORT_POLL_S', 0.05).start()
        mock.patch.object(netplay.Flow, 'AUTO_SEND_POLL_S', 0.05).start()
        self.addCleanup(mock.patch.stopall)

    def tearDown(self):
        self.tmp.cleanup()

    def flow(self, backend=None):
        self.backend = backend or Backend(self.local)
        net = netplay.Network(masterclient=self.master.module(), nat=None, netifs=None, landisco=None)
        config = netplay.FlowConfig(kit=None, release=RELEASE, master_url='http://master.example.org:47100')
        with mock.patch.object(netplay.hoststarts, 'Starts') as starts:
            starts.return_value.start.return_value = types.SimpleNamespace(rows=[], wait=lambda _t: None, refused={})
            return netplay.Flow(config, self.backend, net=net, log=self.logs.append)

    def fields(self, flow):
        return flow.state.view()[3]

    def test_the_requests(self):
        self.assertEqual(netplay.parse_request('REPORT|1|ended|it froze | twice'),
                         netplay.Request('REPORT', on=True, about='ended', text='it froze | twice'))
        self.assertIsNone(netplay.parse_request('REPORT|2|ended|x'))
        self.assertIsNone(netplay.parse_request('REPORT|0|other|x'))
        self.assertEqual(netplay.parse_request('AUTOREPORT|0'), netplay.Request('AUTOREPORT', on=False))
        self.assertEqual(netplay.parse_request('REPORTNOTICE').kind, 'REPORTNOTICE')
        request = netplay.parse_request('REPORT|0|manual|note')
        self.assertEqual(netplay.parse_request(netplay.request_text(request)), request)
        self.assertEqual(netplay.request_hex('REPORT|0|manual|'), 'REPORT|0|manual|'.encode().hex())

    def test_send_report_gives_a_code_linked_to_the_game(self):
        flow = self.flow()
        flow.game_seen(GAME, 2, 3, 'join')
        flow.request('REPORT|0|session|it froze')
        self.assertEqual(self.fields(flow)['report'], {'state': 'sending'})
        self.assertTrue(wait_for(lambda: self.fields(flow)['report'].get('state') == 'sent'))
        shown = self.fields(flow)['report']
        self.assertEqual(shown['code'], 'R-AB01')
        self.assertTrue(shown['linked'])
        self.assertIn('2 game folders', shown['what'])
        self.assertEqual(self.master.sent[0], {'game': GAME, 'slot': 2, 'kind': 'session', 'note': 'it froze',
                                               'names': False, 'auto': False, 'release': RELEASE})
        self.assertEqual(self.backend.clipboard, 'R-AB01')
        self.backend.clipboard = None
        flow.request('COPYREPORT')
        self.assertEqual(self.backend.clipboard, 'R-AB01')

    def test_the_game_is_remembered_across_a_restart(self):
        self.flow().game_seen(GAME, 3)
        again = self.flow()
        self.assertEqual(again.game_now['game_id'], GAME)
        again.request('REPORT|0|manual|')
        self.assertTrue(wait_for(lambda: self.master.sent))
        self.assertEqual((self.master.sent[0]['game'], self.master.sent[0]['slot']), (GAME, 3))

    def test_without_the_master_the_report_is_on_the_desktop(self):
        self.master.up = False
        flow = self.flow()
        flow.request('REPORT|0|error|')
        self.assertTrue(wait_for(lambda: self.fields(flow)['report'].get('state') == 'saved'))
        shown = self.fields(flow)['report']
        self.assertTrue((self.root / shown['name']).is_file())
        self.assertTrue(shown['name'].startswith('X4-Online-report-'))

    def test_the_others_reports_and_a_desync(self):
        flow = self.flow()
        flow.game_seen(GAME, 2)
        self.master.reports = [{'slot': 1, 'kind': 'desync'}, {'slot': 2, 'kind': 'manual'}]
        self.assertTrue(wait_for(lambda: self.fields(flow).get('reports_others')))
        self.assertEqual(self.fields(flow)['reports_others'], [{'slot': 1, 'kind': 'desync'}])   # not its own slot
        self.assertIn('Player 1 (host) sent a problem report for this game. Send yours too: Send report.',
                      flow.state.view()[2])
        flow.lobby_news({'desync': {'tick': 229, 'mismatches': 4}})
        self.assertEqual(self.fields(flow)['trouble'], {'kind': 'desync', 'tick': 229})
        flow.game_seen('fedcba9876543210', 1)                     # a new game: forgotten
        self.assertNotIn('trouble', self.fields(flow))
        self.assertNotIn('reports_others', self.fields(flow))

    def test_a_hosts_own_relay_desync(self):
        flow = self.flow()
        run = self.local / 'runs' / '20261202-120000-lobby1'
        flow.session_running(run_dir=run, tick=lambda: 0)
        flow.check_local_desync(every=0)
        self.assertEqual(self.fields(flow)['trouble'], {'kind': 'desync', 'tick': 229})

    # ---- automatic reports ----
    def test_the_notice_once_per_release_and_the_setting(self):
        flow = self.flow()
        auto = self.fields(flow)['report_auto']
        self.assertEqual((auto['on'], auto['notice']), (True, True))
        self.assertIn('no saves, no personal data', auto['text'])
        flow.request('REPORTNOTICE')
        self.assertEqual(self.fields(flow)['report_auto'], {'on': True, 'notice': False})
        self.assertFalse(self.fields(self.flow())['report_auto']['notice'])   # seen: not again in this release
        flow.request('AUTOREPORT|0')
        self.assertFalse(self.fields(flow)['report_auto']['on'])
        self.assertFalse(report.load_settings(self.local)['auto'])
        self.assertFalse(self.fields(self.flow())['report_auto']['on'])

    def test_a_game_end_is_sent_automatically_with_its_code_shown(self):
        flow = self.flow()
        flow.game_seen(GAME, 1)
        flow.game_over({'outcome': 'played', 'first_desync': 229}, self.local / 'runs' / '20261202-120000-lobby1')
        self.assertTrue(wait_for(lambda: self.fields(flow).get('report_last')))
        self.assertEqual(self.master.sent[0]['kind'], 'crash')   # the made-up folder has a crash note
        self.assertTrue(self.master.sent[0]['auto'])
        self.assertEqual(self.fields(flow)['report_last'], {'code': 'R-AB01', 'kind': 'crash', 'auto': True})
        self.assertEqual(report.queued(self.local), [])
        self.assertEqual(self.fields(self.flow())['report_last']['code'], 'R-AB01')   # after X4 started again

    def test_turned_off_nothing_is_made_or_sent(self):
        flow = self.flow()
        flow.request('AUTOREPORT|0')
        flow.game_over({'outcome': 'played'})
        flow.request('START')   # (no job: ignored)
        time.sleep(0.3)
        self.assertEqual(self.master.sent, [])
        self.assertEqual(report.queued(self.local), [])

    def test_never_during_play_and_offline_it_waits(self):
        backend = Backend(self.local)
        backend.busy = True
        self.master.up = False
        flow = self.flow(backend)
        flow.game_over({'outcome': 'played'})
        self.assertEqual(len(report.queued(self.local)), 1)
        time.sleep(0.3)
        self.assertEqual(self.master.sent, [])
        backend.busy = False
        time.sleep(0.3)                                    # the game is over, but no master answers: it waits
        self.assertEqual((self.master.sent, len(report.queued(self.local))), ([], 1))
        self.master.up = True
        self.assertTrue(wait_for(lambda: self.master.sent, timeout=15))
        self.assertEqual(report.queued(self.local), [])

    def test_a_failed_host_or_join_is_reported_once_in_a_while(self):
        flow = self.flow()
        job = types.SimpleNamespace(cancelled=threading.Event())
        flow.failed(job, ['The master server did not take the game:', 'busy'])
        flow.failed(job, ['again'])
        self.assertTrue(wait_for(lambda: self.master.sent))
        time.sleep(0.3)
        self.assertEqual([sent['kind'] for sent in self.master.sent], ['error'])


if __name__ == '__main__':
    unittest.main()
