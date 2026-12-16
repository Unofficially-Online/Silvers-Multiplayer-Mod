"""Test launchers never send automatic problem reports (lockstep.launcher.netplay.installed_launcher, Flow.auto_refused,
tools/dev/rigenv.py): a launcher that is not the players' installed one sends nothing by itself, X4MP_AUTO_REPORTS=1
turns it on against a test master, a release kit's own master is refused all the same, and the rigs set the variable
for every launcher they start. A fake master and a fake backend (test_report_flow.py)."""
import json
import os
import sys
import tempfile
import time
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
sys.path.insert(0, str(ROOT / 'tools/dev'))
from lockstep.launcher import netplay, report  # noqa: E402
from test_report_flow import RELEASE, FlowCase, wait_for  # noqa: E402
import rigenv  # noqa: E402

MASTER = 'http://master.example.org:47100'   # the fake master's URL (FlowCase.flow)
RUN = 'runs/20261202-120000-lobby1'


def release_kit(folder, master=None, git=False):
    """A release kit's layout: release.json, master.json (with master), repo/ (with git: a checkout's .git)."""
    kit = Path(folder)
    (kit / 'repo').mkdir(parents=True, exist_ok=True)
    (kit / 'release.json').write_text(json.dumps({'release': RELEASE}), encoding='utf-8')
    if master:
        (kit / 'master.json').write_text(json.dumps({'url': master}), encoding='utf-8')
    if git:
        (kit / 'repo' / '.git').write_text('gitdir: elsewhere\n', encoding='utf-8')
    return kit


class InstalledLauncher(unittest.TestCase):
    def test_only_a_release_kits_own_code_is_the_installed_launcher(self):
        with tempfile.TemporaryDirectory() as tmp:
            kit = release_kit(Path(tmp) / 'kit')
            self.assertTrue(netplay.installed_launcher(kit / 'repo'))
            (kit / 'other').mkdir()
            self.assertFalse(netplay.installed_launcher(kit / 'other'))   # not the kit's repo/ folder
            release_kit(kit, git=True)
            self.assertFalse(netplay.installed_launcher(kit / 'repo'))    # a checkout put into a kit
            playtest = Path(tmp) / 'playtest'
            (playtest / 'repo').mkdir(parents=True)
            (playtest / 'kit-manifest.json').write_text('{}', encoding='utf-8')
            self.assertFalse(netplay.installed_launcher(playtest / 'repo'))   # no release.json: a test kit
        self.assertFalse(netplay.installed_launcher())   # this development checkout

    def test_the_variable(self):
        self.assertIsNone(netplay.auto_reports_override({}))
        self.assertIs(netplay.auto_reports_override({'X4MP_AUTO_REPORTS': '0'}), False)
        self.assertIs(netplay.auto_reports_override({'X4MP_AUTO_REPORTS': ' 1 '}), True)
        self.assertIsNone(netplay.auto_reports_override({'X4MP_AUTO_REPORTS': 'yes'}))


class TestLauncherReports(FlowCase):
    installed = False

    def setUp(self):
        super().setUp()
        mock.patch.object(netplay, 'installed_launcher', lambda root=None: self.installed).start()

    def flow(self, backend=None, kit=None):
        self.backend = backend or Backend(self.local)
        net = netplay.Network(masterclient=self.master.module(), nat=None, netifs=None, landisco=None)
        config = netplay.FlowConfig(kit=kit, release=RELEASE, master_url=MASTER)
        with mock.patch.object(netplay.hoststarts, 'Starts') as starts:
            starts.return_value.start.return_value = types.SimpleNamespace(rows=[], wait=lambda _t: None, refused={})
            return netplay.Flow(config, self.backend, net=net, log=self.logs.append)

    def played(self, flow):
        flow.game_over({'outcome': 'played', 'first_desync': 229}, self.local / RUN)

    def test_a_test_launcher_sends_nothing_by_itself(self):
        flow = self.flow()
        self.assertFalse(self.fields(flow)['report_auto']['on'])
        self.played(flow)
        flow.request('REPORTNOTICE')   # a save of the settings in this launcher
        time.sleep(0.3)
        self.assertEqual((self.master.sent, report.queued(self.local)), ([], []))
        self.assertTrue(report.load_settings(self.local)['auto'])   # the file keeps the player's default

    def test_the_installed_launcher_sends_by_itself(self):
        self.installed = True
        flow = self.flow(kit=types.SimpleNamespace(root=release_kit(self.root / 'kit', MASTER)))
        self.assertTrue(self.fields(flow)['report_auto']['on'])
        self.played(flow)
        self.assertTrue(wait_for(lambda: self.master.sent, timeout=15))   # the players' own master: sent
        self.assertNotIn(netplay.TEST_REFUSED_LINE, ' '.join(self.logs))

    def test_the_variable_turns_a_test_launcher_on_against_a_test_master(self):
        other = types.SimpleNamespace(root=release_kit(self.root / 'kit', 'http://lobby.example.net:47100'))
        with mock.patch.dict('os.environ', {netplay.AUTO_REPORTS_VARIABLE: '1'}):
            flow = self.flow(kit=other)
            self.assertTrue(self.fields(flow)['report_auto']['on'])
            self.played(flow)
            self.assertTrue(wait_for(lambda: self.master.sent, timeout=15))
        self.assertTrue(self.master.sent[0]['auto'])

    def test_the_variable_0_keeps_the_installed_launcher_quiet(self):
        self.installed = True
        with mock.patch.dict('os.environ', {netplay.AUTO_REPORTS_VARIABLE: '0'}):
            flow = self.flow()
            self.assertFalse(self.fields(flow)['report_auto']['on'])
            self.played(flow)
            time.sleep(0.3)
        self.assertEqual(self.master.sent, [])

    def test_the_guard_refuses_a_release_kits_master(self):
        kit = types.SimpleNamespace(root=release_kit(self.root / 'kit', MASTER + '/'))   # the kit's own spelling
        with mock.patch.dict('os.environ', {netplay.AUTO_REPORTS_VARIABLE: '1'}):   # a rig that forgot the fake master
            flow = self.flow(kit=kit)
            self.played(flow)
            flow.request('AUTOREPORT|1')   # a click on the page: still nothing to that master
            flow.session_started.set()
            self.assertIsNone(flow.start_desync_report(229, 'syncview'))
            flow.auto_wake.set()
            time.sleep(0.4)
        self.assertEqual(self.master.sent, [])
        self.assertIn('netplay: ' + netplay.TEST_REFUSED_LINE + ' (the master of kit/master.json)', self.logs)

    def test_the_guard_leaves_a_queue_waiting_and_sends_a_report_made_by_hand(self):
        installed = self.flow()   # a queue made before (an installed launcher of the same PC, while a game ran)
        self.backend.busy = True
        installed.installed = True
        installed.report_settings['auto'] = True
        installed.auto_report('ended', wait=True)
        self.assertEqual(len(report.queued(self.local)), 1)
        installed.report_settings['auto'] = False   # that launcher is gone (its sender thread stays in this test)
        kit = types.SimpleNamespace(root=release_kit(self.root / 'kit', MASTER))
        flow = self.flow(kit=kit)
        flow.report_settings['auto'] = True
        self.assertEqual(flow.send_auto_queue(), [])
        self.assertEqual((self.master.sent, len(report.queued(self.local))), ([], 1))   # waits, is dropped in a week
        flow.request('REPORT|0|session|by hand')
        self.assertTrue(wait_for(lambda: self.master.sent, timeout=15))
        self.assertEqual(self.master.sent[0]['kind'], 'session')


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


class Rigs(unittest.TestCase):
    def test_quiet(self):
        with mock.patch.dict('os.environ'):
            os.environ.pop(rigenv.VARIABLE, None)
            self.assertEqual(rigenv.quiet({})[rigenv.VARIABLE], '0')
            self.assertEqual(rigenv.quiet({rigenv.VARIABLE: '1'})[rigenv.VARIABLE], '1')   # the job's own choice
            os.environ[rigenv.VARIABLE] = '1'   # the caller's choice goes on to the child
            self.assertEqual(rigenv.quiet({})[rigenv.VARIABLE], '1')
            os.environ.pop(rigenv.VARIABLE)
            rigenv.quiet()
            self.assertEqual(os.environ[rigenv.VARIABLE], '0')
        self.assertEqual(rigenv.VARIABLE, netplay.AUTO_REPORTS_VARIABLE)

    def test_every_rig_that_starts_a_launcher_is_quiet(self):
        # the live rigs of tools/dev: their launchers (and a test PC's job: laptop_run's spec env) get the variable
        for name in ('release_check.py', 'netplay_live_check.py', 'action_tests.py', 'showcase/take.py'):
            text = (ROOT / 'tools/dev' / name).read_text(encoding='utf-8')
            main = text[text.rindex("if __name__ == '__main__':"):]
            self.assertIn('rigenv.quiet()', main, name)
        laptop = (ROOT / 'tools/dev/laptop_run.py').read_text(encoding='utf-8')
        self.assertIn("'env': quiet(dict(env or {}))", laptop)


if __name__ == '__main__':
    unittest.main()
