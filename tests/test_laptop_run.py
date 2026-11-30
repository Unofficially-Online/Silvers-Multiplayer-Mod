"""tools/dev/laptop_run.py: its pure parts (paths, the task XML, the command lines it writes, the release_check and x4ls
arguments, the parsers of a job's output and samples, the laptop lock). No ssh, no laptop, no X4."""
import base64
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('laptop_run', ROOT / 'tools/dev/laptop_run.py')
lr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lr)

NS = {'t': 'http://schemas.microsoft.com/windows/2004/02/mit/task'}


class Paths(unittest.TestCase):
    def test_win_joins_with_backslashes(self):
        self.assertEqual(lr.win('C:\\x4mp', 'rk22', 'save/overlay'), 'C:\\x4mp\\rk22\\save\\overlay')
        self.assertEqual(lr.win('C:\\x4mp\\', '\\rk22\\'), 'C:\\x4mp\\rk22')
        self.assertEqual(lr.scp_path('C:\\x4mp\\rk22\\dll'), 'C:/x4mp/rk22/dll')

    def test_ps_literal_and_encoding(self):
        self.assertEqual(lr.ps_literal("it's"), "'it''s'")
        self.assertEqual(base64.b64decode(lr.encoded('Get-Date')).decode('utf-16-le'), 'Get-Date')


class Profiles(unittest.TestCase):
    def test_solo_client_takes_the_first_profile(self):
        # the launcher: client k takes ALL_PROFILES[(first + k - 1) % 8]
        for solo in (1, 2, 3):
            first = lr.first_profile_for((45850, 45851), solo)
            self.assertEqual(lr.ALL_PROFILES[(first + solo - 1) % 8], 45850)

    def test_pair_takes_neighbours(self):
        self.assertEqual(lr.first_profile_for((45850, 45851)), 0)
        self.assertEqual(lr.first_profile_for((45855, 45856)), 4)
        with self.assertRaises(ValueError):
            lr.first_profile_for((45850, 45853))
        with self.assertRaises(ValueError):
            lr.first_profile_for((123456789,))


class Task(unittest.TestCase):
    def test_task_xml_one_off_interactive_normal_priority(self):
        text = lr.task_xml('C:\\Windows\\System32\\cmd.exe', '/c start "a & b" /min x', 'laptop\\player', 'job <1>', hours=3)
        root = ET.fromstring(text.split('\n', 1)[1])
        self.assertEqual(root.find('t:Triggers/t:TimeTrigger/t:StartBoundary', NS).text, '2020-01-01T00:00:00')   # in the past
        self.assertEqual(root.find('t:Principals/t:Principal/t:LogonType', NS).text, 'InteractiveToken')
        self.assertEqual(root.find('t:Principals/t:Principal/t:UserId', NS).text, 'laptop\\player')
        settings = root.find('t:Settings', NS)
        self.assertEqual(settings.find('t:Priority', NS).text, '4')
        self.assertEqual(settings.find('t:DisallowStartIfOnBatteries', NS).text, 'false')
        self.assertEqual(settings.find('t:StopIfGoingOnBatteries', NS).text, 'false')
        self.assertEqual(settings.find('t:StartWhenAvailable', NS).text, 'false')
        self.assertEqual(settings.find('t:ExecutionTimeLimit', NS).text, 'PT3H')
        self.assertEqual(root.find('t:Actions/t:Exec/t:Arguments', NS).text, '/c start "a & b" /min x')
        self.assertEqual(root.find('t:RegistrationInfo/t:Description', NS).text, 'job <1>')

    def test_cmd_arg_round_trips(self):
        args = ['plain', 'with space', 'C:\\dir with space\\', 'quote"inside', 'tail\\\\', '']
        line = ' '.join(lr.cmd_arg(a) for a in args)
        if sys.platform == 'win32':
            out = subprocess.run([sys.executable, '-c', 'import sys, json; print(json.dumps(sys.argv[1:]))'], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0)
            import ctypes
            from ctypes import wintypes
            n = ctypes.c_int()
            fn = ctypes.windll.shell32.CommandLineToArgvW
            fn.restype = ctypes.POINTER(wintypes.LPWSTR)
            got = fn('x.exe ' + line, ctypes.byref(n))
            self.assertEqual([got[i] for i in range(1, n.value)], args)
        self.assertEqual(lr.cmd_arg('C:\\x4mp\\rk22'), 'C:\\x4mp\\rk22')
        self.assertEqual(lr.cmd_arg('a b'), '"a b"')
        self.assertEqual(lr.cmd_arg('C:\\a b\\'), '"C:\\a b\\\\"')

    def test_driver_command(self):
        command, arguments = lr.driver_command('C:\\x4mp\\venv-bench\\Scripts\\python.exe', 'C:\\x4mp\\rk22\\laptop_run.py',
                                               'C:\\x4mp\\rk22\\jobs\\perf-s1-1', 'laptop_run perf-s1-1')
        self.assertEqual(command, 'C:\\Windows\\System32\\cmd.exe')
        self.assertEqual(arguments, '/c start "laptop_run perf-s1-1" /min C:\\x4mp\\venv-bench\\Scripts\\python.exe -u '
                                    'C:\\x4mp\\rk22\\laptop_run.py remote --job C:\\x4mp\\rk22\\jobs\\perf-s1-1')


class Arguments(unittest.TestCase):
    def test_pick_save(self):
        self.assertEqual(lr.pick_save(['c3-t18000.xml.gz', 'session.json', 'overlay', 'spec.json']), 'c3-t18000.xml.gz')
        with self.assertRaises(SystemExit):
            lr.pick_save(['a.xml.gz', 'b.xml.gz'])
        with self.assertRaises(SystemExit):
            lr.pick_save(['session.json'])

    def test_perf_argv_solo(self):
        argv = lr.perf_argv('C:\\x4mp\\rk22', 'C:\\x4mp\\rk22\\dll\\x4lan_gate_64.dll', 'c3-t18000.xml.gz', 6, 0,
                            'C:\\x4ls-lanes-bench', 1, solo=1, tag='-lap')
        self.assertEqual(argv, ['perf', '--candidate', 'C:\\x4mp\\rk22\\dll\\x4lan_gate_64.dll',
                                '--save', 'C:\\x4mp\\rk22\\save\\c3-t18000.xml.gz', '--session', 'C:\\x4mp\\rk22\\save\\session.json',
                                '--recipe', 'C:\\x4mp\\rk22\\save\\overlay', '--minutes', '6', '--repeat', '1', '--first-profile', '0',
                                '--lanes', 'C:\\x4ls-lanes-bench', '--display', '1', '--solo', '1', '--tag=-lap'])

    def test_perf_argv_pair_parses_in_release_check(self):
        argv = lr.perf_argv('C:\\x4mp\\rk22', 'D.dll', 's.xml.gz', 2.5, 0, 'L', 0, keep_logs=True, size='1280x720', tag='-warm',
                            session=None, recipe=None, extra=['--sample-ms', '5'])
        self.assertNotIn('--solo', argv)
        self.assertNotIn('--session', argv)
        self.assertIn('--keep-logs', argv)
        self.assertEqual(argv[argv.index('--minutes') + 1], '2.5')
        self.assertEqual(argv[-2:], ['--sample-ms', '5'])
        rc_spec = importlib.util.spec_from_file_location('release_check_for_laptop', ROOT / 'tools/dev/release_check.py')
        rc = importlib.util.module_from_spec(rc_spec)
        rc_spec.loader.exec_module(rc)
        seen = {}

        def fake(args):
            seen.update(vars(args))
            return 0
        rc.cmd_perf = fake
        self.assertEqual(rc.main(argv), 0)
        self.assertEqual((seen['first_profile'], seen['lanes'], seen['display'], seen['minutes'], seen['solo'], seen['locks'], seen['tag']),
                         (0, 'L', 0, 2.5, None, False, '-warm'))

    def test_play_argv(self):
        argv = lr.play_argv('O', 'S', 'C:\\l', 1, solo=2)
        self.assertEqual(argv, ['play', '--overlay', 'O', '--snapshot', 'S', '--close-when-over', '--never-focus', '--size', '960x540',
                                '--lanes', 'C:\\l', '--display', '1', '--solo', '2'])
        self.assertEqual(lr.play_argv('O', 'S', 'L', 0, clients=3)[-2:], ['--clients', '3'])
        self.assertNotIn('--display', lr.play_argv('O', 'S', 'L', 0))


class Parsers(unittest.TestCase):
    def test_run_dirs(self):
        text = ('15:01:02 perf-x-candidate-r1: solo 1, profiles 45850\n'
                '15:09:03 perf-x-candidate-r1: run C:\\x4mp\\rk22\\repo\\.local\\runs\\20261128-150102 (490 s)\n'
                '15:09:04 C:\\x4mp\\rk22\\repo\\.local\\runs\\20261128-150102: raw logs and saves removed (30 MB)\n'
                'x4ls: run folder C:\\x4mp\\rk22\\repo\\.local\\runs\\20261128-151000\n')
        self.assertEqual(lr.run_dirs(text), ['C:\\x4mp\\rk22\\repo\\.local\\runs\\20261128-150102',
                                             'C:\\x4mp\\rk22\\repo\\.local\\runs\\20261128-151000'])
        self.assertEqual(lr.run_dirs('no runs'), [])

    def test_primary_display(self):
        self.assertEqual(lr.primary_display([{'device': '\\\\.\\DISPLAY2', 'primary': False}, {'device': '\\\\.\\DISPLAY1', 'primary': True}]), 1)
        self.assertEqual(lr.primary_display([{'device': 'odd', 'primary': True}]), 0)
        self.assertEqual(lr.primary_display(None), 0)

    def test_foreign_x4(self):
        procs = [{'pid': 1, 'cmd': '"C:\\x4ls-lanes-bench\\c1\\X4.exe" -personalfolderid 45850'},
                 {'pid': 2, 'cmd': '"C:\\Program Files (x86)\\Steam\\steamapps\\common\\X4 Foundations\\X4.exe"'},
                 {'pid': 3, 'cmd': None}]
        self.assertEqual([p['pid'] for p in lr.foreign_x4(procs, ['C:/x4ls-lanes-bench', 'C:\\x4mp\\rk22'])], [2, 3])

    def test_memory_need(self):
        self.assertEqual(lr.memory_need(25, 2, 12), '')
        self.assertIn('2 X4 need 24', lr.memory_need(15.6, 2, 12))
        self.assertEqual(lr.memory_need(15.6, 2, 7), '')

    def test_overlay_name(self):
        self.assertEqual(lr.overlay_name('DED574B5-45A0-4F42-8737-46345C09C238'), 'best performance')
        self.assertEqual(lr.overlay_name(''), 'unknown')

    def test_counters_summary(self):
        text = ('"(PDH-CSV 4.0)","\\\\LAPTOP\\Memory\\Available MBytes","\\\\LAPTOP\\Memory\\Page Reads/sec",'
                '"\\\\LAPTOP\\Processor Information(_Total)\\% Processor Performance","\\\\LAPTOP\\Processor Information(_Total)\\Processor Frequency"\n'
                '"11/28/2026 15:00:00.000","9000","0.0","240","2000"\n'
                '"11/28/2026 15:00:05.000","8000","4.0","220","2000"\n'
                '"11/28/2026 15:00:10.000"," ","","",""\n')
        c = lr.counters_summary(text)
        self.assertEqual(c['Available MBytes']['min'], 8000)
        self.assertEqual(c['Page Reads/sec']['mean'], 2.0)
        self.assertEqual(c['% Processor Performance']['n'], 2)
        self.assertEqual(lr.counters_summary(''), {})

    def test_gpu_summary(self):
        text = ('2026/11/28 15:00:00.000, NVIDIA GeForce RTX 5080 Laptop GPU, P0, 2400 MHz, 11000 MHz, 90.50 W, 70, 80 %, 6000 MiB\n'
                '2026/11/28 15:00:05.000, NVIDIA GeForce RTX 5080 Laptop GPU, P2, 2600 MHz, 11000 MHz, 100.50 W, 72, 90 %, 6100 MiB\n'
                'garbage line\n')
        g = lr.gpu_summary(text)
        self.assertEqual(g['name'], 'NVIDIA GeForce RTX 5080 Laptop GPU')
        self.assertEqual(g['pstate'], 'P0,P2')
        self.assertEqual(g['clocks.gr']['mean'], 2500)
        self.assertEqual(g['utilization.gpu']['max'], 90)
        self.assertAlmostEqual(g['power.draw']['mean'], 95.5)

    def test_memory_summary(self):
        lines = [json.dumps({'avail_gb': 9.5, 'pagefile_gb': 1.0, 'plugged': True, 'x4': {'10': {'rss_gb': 5.0, 'private_gb': 6.0}}}),
                 json.dumps({'avail_gb': 7.25, 'pagefile_gb': 1.5, 'plugged': True, 'x4': {'10': {'rss_gb': 6.5, 'private_gb': 5.5}, '11': {'rss_gb': 1, 'private_gb': 1}}}),
                 'not json']
        m = lr.memory_summary(lines)
        self.assertEqual(m['least_avail_gb'], 7.25)
        self.assertEqual(m['x4']['10'], {'rss_gb': 6.5, 'private_gb': 6.0})
        self.assertIs(m['on_battery'], False)
        self.assertEqual(m['pagefile_rise_gb'], 0.5)
        self.assertIs(lr.memory_summary([json.dumps({'avail_gb': 1, 'plugged': False})])['on_battery'], True)
        self.assertIsNone(lr.memory_summary([])['on_battery'])
        self.assertIsNone(lr.memory_summary([])['pagefile_rise_gb'])

    def test_profile_table(self):
        profile = {'2': {'tps': 13.52, 'tick_us': 61234.0, 'cpu_us': 70100.0, 'frames_per_tick': 2.0, 'shown_us': 36980.0,
                         'frame_us': None, 'ticks': [600, 10800], 'other_x4': 0},
                   '1': {'tps': 14.0, 'tick_us': 60000.0, 'cpu_us': None, 'frames_per_tick': None, 'shown_us': None, 'ticks': None}}
        rows = lr.profile_rows(profile)
        self.assertEqual([k for k, _ in rows], [1, 2])
        self.assertEqual(rows[1][1]['tps'], '13.5')
        self.assertEqual(rows[1][1]['tick_us'], '61.2')
        self.assertEqual(rows[1][1]['ticks'], '600..10800')
        self.assertEqual(rows[0][1]['cpu_us'], '-')
        self.assertIn('client 2: ticks/s 13.5, per tick ms 61.2', lr.profile_table('run', profile)[1])

    def test_file_listing_and_small_files(self):
        files = lr.file_listing('120|release-check-profile.json\r\n52428800|client1\\engine-output.log\n9|summary.json\nbad line\n|x\n')
        self.assertEqual(files, {'release-check-profile.json': 120, 'client1/engine-output.log': 52428800, 'summary.json': 9})
        self.assertEqual(lr.small_files(files, 8), ['release-check-profile.json', 'summary.json'])
        self.assertEqual(lr.small_files(files, 50), ['client1/engine-output.log', 'release-check-profile.json', 'summary.json'])

    def test_fresh_folders_are_new_and_never_cleared(self):
        with tempfile.TemporaryDirectory() as tmp:
            old = lr.STAGING
            lr.STAGING = Path(tmp) / 'staging'
            try:
                with lr.fresh_folder() as a:
                    (a / 'job.json').write_text('{}', encoding='utf-8')
                with lr.fresh_folder() as b:
                    pass
            finally:
                lr.STAGING = old
            self.assertNotEqual(a, b)
            self.assertTrue((a / 'job.json').exists())        # left in place after the call

    def test_lanes_views_are_the_c_folders(self):
        self.assertEqual(lr.lanes_views(['c2', 'c10', 'c1', 'logs', 'cx', 'c', 'C3x']), ['c1', 'c2', 'c10'])
        self.assertEqual(lr.lanes_views([]), [])

    def test_pick_lanes_skips_folders_with_views(self):
        base = 'C:\\x4ls-lanes-bench'
        tree = {base: ['c1', 'c2', 'logs'], base + '-2': ['c1'], base + '-3': ['logs']}
        asked = []
        def listing(path):
            asked.append(path)
            return tree.get(path, [])
        path, skipped = lr.pick_lanes(base, listing)
        self.assertEqual(path, base + '-3')   # -3 holds no view (a folder without c<N> is free)
        self.assertEqual(skipped, [(base, ['c1', 'c2']), (base + '-2', ['c1'])])
        self.assertEqual(asked, [base, base + '-2', base + '-3'])
        # the default itself when it is empty or missing
        self.assertEqual(lr.pick_lanes(base, lambda p: []), (base, []))
        # every candidate full: refused, never a folder with views
        with self.assertRaises(SystemExit):
            lr.pick_lanes(base, lambda p: ['c1'], limit=3)

    def test_only_the_default_lanes_are_replaced(self):
        """main() swaps the default lanes for a free one; lanes named with --lanes stay as given."""
        calls = []
        class FakeLaptop:
            def __init__(self, args):
                self.args = args
            def free_lanes(self, default):
                calls.append(default)
                return default + '-2'
            def probe(self):
                return None
            def job(self, kind, argv, clients, label, env=None, extra=None):
                return argv
            class r:
                @staticmethod
                def ps(script, **k):
                    return ''
        saved = lr.Laptop
        try:
            lr.Laptop = FakeLaptop
            argv = lr.main(['play', '--name', 'n', '--overlay', 'o', '--snapshot', 's', '--display', '1'])
            self.assertEqual(calls, [lr.LANES])
            self.assertIn(lr.LANES + '-2', argv)
            calls.clear()
            argv = lr.main(['play', '--name', 'n', '--overlay', 'o', '--snapshot', 's', '--display', '1', '--lanes', 'C:\\x4ls-lanes-mine'])
            self.assertEqual(calls, [])
            self.assertIn('C:\\x4ls-lanes-mine', argv)
        finally:
            lr.Laptop = saved

    def test_the_tool_deletes_nothing_recursively(self):
        """The user's rule (28 Nov): no recursive or wildcard deletes on this PC or the laptop."""
        text = (ROOT / 'tools/dev/laptop_run.py').read_text(encoding='utf-8')
        for word in ('rmtree', 'TemporaryDirectory', 'rmdir /s', 'del /s', 'rm -r', 'Remove-Item -Recurse', '-Recurse -Force'):
            self.assertNotIn(word, text)
        self.assertNotRegex(text, r'Remove-Item[^;\n]*-Recurse')

    def test_shown_frames_of_a_flat_counter(self):
        p = {'tps': 25.0, 'frames_per_tick': None, 'shown_us': None, 'timing': {'RENDER_DISPLAY.render_frames': 3.0}, 'rates': {}}
        self.assertEqual((lr.shown_frames(p)['frames_per_tick'], lr.shown_frames(p)['shown_us']), (1.0, 40000.0))
        self.assertIsNone(lr.shown_frames(dict(p, timing={}))['frames_per_tick'])
        self.assertEqual(lr.shown_frames(dict(p, frames_per_tick=1.5))['frames_per_tick'], 1.5)
        self.assertEqual(lr.profile_rows({'1': p})[0][1]['shown_us'], '40.0')

    def test_push_plan(self):
        self.assertEqual(lr.push_plan({'a': '1', 'b': '2', 'c/d': '3'}, {'a': '1', 'b': 'x'}), ['b', 'c/d'])

    def test_summary_lines_of_a_fetched_job(self):
        with tempfile.TemporaryDirectory() as tmp:
            job = Path(tmp)
            (job / '20261128-150102').mkdir()
            (job / '20261128-150102' / 'release-check-profile.json').write_text(json.dumps(
                {'1': {'tps': 20.0, 'tick_us': 45000.0, 'ticks': [600, 3000]}}), encoding='utf-8')
            (job / 'job' / 'samples').mkdir(parents=True)
            (job / 'job' / 'samples' / 'memory.jsonl').write_text(json.dumps({'avail_gb': 8.0, 'x4': {'5': {'rss_gb': 7.0, 'private_gb': 8.0}}}) + '\n',
                                                                   encoding='utf-8')
            lines = lr.summary_lines([job])
        self.assertTrue(lines[0].startswith('20261128-150102'))
        self.assertIn('ticks/s 20.0', lines[0])
        self.assertIn('least available 8.0 GB; page file use rose - GB; X4 pid 5 working set 7.0 GB', lines[1])


PM_HEAD = ('Application,ProcessID,SwapChainAddress,PresentRuntime,SyncInterval,PresentFlags,AllowsTearing,PresentMode,CPUStartQPCTime,'
           'FrameTime,CPUBusy,CPUWait,GPULatency,GPUTime,GPUBusy,GPUWait,DisplayLatency,DisplayedTime,AnimationError,AnimationTime,'
           'MsFlipDelay,AllInputToPhotonLatency,ClickToPhotonLatency\n')


def pm_row(app, pid, t, frame, cpu=10.0, gpu=5.0, displayed='16.6'):
    return '%s,%d,0x0,Other,0,0,1,Composed: Copy with GPU GDI,%.4f,%.4f,%.4f,0,1,%.4f,%.4f,0,20,%s,NA,NA,NA,NA,NA\n' % (
        app, pid, t, frame, cpu, gpu, gpu, displayed)


class Vanilla(unittest.TestCase):
    def test_game_rate_is_the_slope(self):
        self.assertAlmostEqual(lr.game_rate([(100.0 + i, 615.0 + 0.5 * i) for i in range(60)]), 0.5)
        self.assertAlmostEqual(lr.game_rate([(0, 1.0), (1, None), (2, 3.0)]), 1.0)
        self.assertIsNone(lr.game_rate([(0, 5.0), (1, 5.0)]))
        self.assertIsNone(lr.game_rate([]))

    def test_presentmon_summary_windows_one_application(self):
        text = PM_HEAD + ''.join(pm_row('X4.exe', 7, 1000.0 + 40 * i, 40.0, cpu=30.0 + i % 2) for i in range(101))
        text += pm_row('dwm.exe', 3, 1500.0, 16.0) + pm_row('X4.exe', 7, 9e9, 40.0, displayed='NA')
        pm = lr.presentmon_summary(text, 1000.0, 5000.0)
        self.assertEqual(pm['frames'], 101)
        self.assertAlmostEqual(pm['fps'], 25.0)
        self.assertAlmostEqual(pm['frametime_ms']['p50'], 40.0)
        self.assertAlmostEqual(pm['cpubusy_ms'], 30.0 + 50 / 101.0)
        self.assertEqual((pm['displayed'], pm['pids']), (101, ['7']))
        self.assertEqual(lr.presentmon_summary(text, 1100.0, 1200.0)['frames'], 3)
        self.assertEqual(lr.presentmon_summary(PM_HEAD), {})
        self.assertEqual(lr.presentmon_summary(text, app='nothing.exe'), {})

    def test_relay_window_and_counter_time(self):
        text = ''.join('{"tick":%d,"released_at":%.3f,"rows":{}}\n' % (t, 5000 + t / 24.0) for t in range(0, 1201, 100))
        first, last, t0, t1 = lr.relay_window(text, skip=600)
        self.assertEqual((t0, t1), (600, 1200))
        self.assertAlmostEqual(last - first, 25.0)
        self.assertIsNone(lr.relay_window(text, skip=1200))
        self.assertAlmostEqual(lr.to_qpc(5025.0, {'time': 5000.0, 'qpc_ms': 100.0}), 25100.0)
        self.assertAlmostEqual(lr.from_qpc(25100.0, {'time': 5000.0, 'qpc_ms': 100.0}), 5025.0)

    def test_clock_rates_from_sampler_rows(self):
        rows = [json.dumps({'t': 100.0 + 5 * i, 'x4': {'7': {'rss_gb': 7, 'game': 600.0 + 4 * i}, '8': {'rss_gb': 7}}}) for i in range(20)]
        rows.append('not json')
        self.assertEqual(set(lr.clock_rates(rows)), {'7'})
        self.assertAlmostEqual(lr.clock_rates(rows)['7'], 0.8)
        self.assertAlmostEqual(lr.clock_rates(rows, 120.0, 150.0)['7'], 0.8)
        self.assertEqual(lr.clock_rates(rows, 1000.0), {})

    def test_thread_breakdown_groups_by_start_and_name(self):
        rows = [json.dumps({'t': 100.0, 'pid': '7', 'cpu': {'1': 10.0, '2': 1.0, '3': 1.0}, 'new': {
                    '1': ['other', ''], '2': ['0x1a1b9a4', 'JobThread #00'], '3': ['0x1a1b9a4', 'JobThread #01']}}),
                json.dumps({'t': 110.0, 'pid': '7', 'cpu': {'1': 18.0, '2': 2.0, '3': 1.5, '4': 3.0}, 'new': {'4': ['0x174fe04', 'Main()']}}),
                json.dumps({'t': 500.0, 'pid': '7', 'cpu': {'1': 99.0}, 'new': {}})]
        b = lr.thread_breakdown(rows, 90.0, 200.0)['7']
        self.assertEqual(b['span_s'], 10.0)
        self.assertAlmostEqual(b['total_s'], 8.0 + 1.0 + 0.5 + 3.0)
        groups = {(g['start'], g['desc']): g for g in b['groups']}
        self.assertEqual(groups[('0x1a1b9a4', 'JobThread')]['threads'], 2)
        self.assertAlmostEqual(groups[('0x1a1b9a4', 'JobThread')]['cpu_s'], 1.5)
        self.assertAlmostEqual(groups[('0x174fe04', 'Main()')]['cpu_s'], 3.0)       # born in the window: counted from 0
        self.assertEqual(b['threads'][0]['tid'], '1')
        lines = lr.thread_lines('run', {'7': b})
        self.assertIn('1.25 cores over 10 s', lines[0])
        self.assertIn('0x1a1b9a4 "JobThread" x2 0.15 cores', lines[0])
        self.assertIn('tid 1 other 0.80 cores', lines[1])
        self.assertEqual(lr.thread_breakdown(rows, 400.0), {})

    def test_log_tail_counts_the_reset_of_a_load(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / 'vanilla.log'
            log.write_text('Logfile started\n[General] 0.00 menu\n[General] 25.46 menu\n', encoding='latin-1')
            tail = lr.LogTail(log)
            tail.read()
            self.assertEqual((tail.stamp, tail.resets), (25.46, 0))
            with open(log, 'a', encoding='latin-1') as f:
                f.write('[General] 0.00 load\n[=ERROR=] 615.93 [Scripts] something\n')
            tail.read()
            self.assertEqual((tail.stamp, tail.resets), (615.93, 1))
            self.assertIn('Logfile started', tail.text)

    def test_frame_lines_of_a_vanilla_and_a_perf_job(self):
        with tempfile.TemporaryDirectory() as tmp:
            van = Path(tmp) / 'vanilla-1'
            (van / 'job' / 'samples').mkdir(parents=True)
            (van / 'job' / 'samples' / 'presentmon.csv').write_text(
                PM_HEAD + ''.join(pm_row('X4.exe', 9, 10000.0 + 20 * i, 20.0) for i in range(301)), encoding='utf-8')
            (van / 'job' / 'vanilla.json').write_text(json.dumps({
                'window': {'t0': 100.0, 't1': 106.0, 'qpc0': 10000.0, 'qpc1': 16000.0}, 'game0': 700.0, 'game1': 706.0, 'game_rate': 1.0,
                'cpu_s': 3.0, 'modules_of_ours': [], 'x4lan_rows': 0}), encoding='utf-8')
            lines = lr.frame_lines(van)
            self.assertIn('game time 1.000x real time', lines[0])
            self.assertIn('500.0 ms per wall second', lines[0])
            self.assertIn('10.0 ms per frame', lines[0])
            self.assertIn('50.0 fps (301 frames in 6 s)', lines[1])
            perf = Path(tmp) / 'perf-1'
            (perf / 'job' / 'samples').mkdir(parents=True)
            (perf / '20261128-1').mkdir()
            (perf / '20261128-1' / 'native-inputs.jsonl').write_text(
                ''.join('{"tick":%d,"released_at":%.3f,"rows":{}}\n' % (t, 2000 + t / 24.0) for t in range(0, 1201, 10)), encoding='utf-8')
            (perf / 'job' / 'samples' / 'clock.json').write_text(json.dumps({'time': 9000.0, 'qpc_ms': 2000000.0}), encoding='utf-8')
            (perf / 'job' / 'samples' / 'presentmon.csv').write_text(
                PM_HEAD + ''.join(pm_row('X4.exe', 4, 2000000.0 + 1000.0 * i / 24.0, 41.7) for i in range(1300)), encoding='utf-8')
            (perf / 'job' / 'samples' / 'memory.jsonl').write_text(''.join(json.dumps(
                {'t': 9000.0 + i, 'x4': {'4': {'game': 600.0 + 0.8 * i}}}) + chr(10) for i in range(60)), encoding='utf-8')
            line = lr.frame_lines(perf)[0]
            self.assertIn('20261128-1 frames', line)
            self.assertIn('24.0 fps', line)
            self.assertIn('game 0.800x real time (ticks 600..1200)', line)
            self.assertIn('X4 pid 4 game clock 0.800x', line)


class Watchdog(unittest.TestCase):
    def test_watchdog_due_after_three_low_samples(self):
        self.assertFalse(lr.watchdog_due([5, 0.9, 0.8], 1.0))
        self.assertTrue(lr.watchdog_due([5, 0.9, 0.8, 0.7], 1.0))
        self.assertFalse(lr.watchdog_due([0.5, 0.4, 2.0], 1.0))
        self.assertFalse(lr.watchdog_due([0.1, 0.1, 0.1], 0))
        self.assertFalse(lr.watchdog_due([0.9, None, 0.9], 1.0))
        self.assertTrue(lr.watchdog_due([5, 0.4], 1.0))         # below half the floor: at once
        self.assertFalse(lr.watchdog_due([], 1.0))

    def test_watchdog_fires_on_the_crisis_run_readings(self):
        """29 Nov: 0.81 GB available for about 10 s (5 s rows 2.1, 0.81, 0.81, 1.03); the 1 s guard stops the job."""
        readings = iter([2.1, 1.6, 0.95, 0.81, 0.81, 0.81, 0.81, 1.03, 1.2] + [1.2] * 100)
        killed = []
        with tempfile.TemporaryDirectory() as tmp:
            s = lr.Samplers(Path(tmp) / 's', floor_gb=1.0, marks=['C:/x4ls-lanes-bench'], guard_every=0.01,
                            available=lambda: next(readings), killer=lambda: killed.append(1))
            s.start_guard()
            s.guard_thread.join(5)
        self.assertEqual(killed, [1])
        self.assertIn('below 1 GB', s.fired)
        # off without a floor or without marks
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIsNone(lr.Samplers(Path(tmp) / 's', floor_gb=0, marks=['x']).start_guard().guard_thread)
            self.assertIsNone(lr.Samplers(Path(tmp) / 't', floor_gb=1.0, marks=[]).start_guard().guard_thread)

    def test_marks_match_folders_only(self):
        marks = ['c:\\x4ls-lanes-bench']
        self.assertTrue(lr.marks_match('"c:\\x4ls-lanes-bench\\c1\\x4.exe" -personalfolderid 45855', marks))
        self.assertFalse(lr.marks_match('"c:\\x4ls-lanes-bench-2\\c1\\x4.exe"', marks))
        self.assertTrue(lr.marks_match('x4.exe --lanes c:\\x4ls-lanes-bench', marks))
        self.assertFalse(lr.marks_match('anything', []))

    def test_marks_are_lowercase_backslash(self):
        with tempfile.TemporaryDirectory() as tmp:
            s = lr.Samplers(Path(tmp) / 's', marks=['C:/x4ls-lanes-Bench', None])
        self.assertEqual(s.marks, ['c:\\x4ls-lanes-bench'])


class LockTests(unittest.TestCase):
    def test_take_wait_and_release(self):
        with tempfile.TemporaryDirectory() as tmp:
            said = []
            a = lr.Lock('X4-Multiplayer-a', 'bench', root=tmp, poll=0.01, say=said.append)
            a.acquire()
            self.assertTrue(a.took)
            self.assertTrue((Path(tmp) / 'laptop' / 'owner.txt').read_text(encoding='utf-8').startswith('X4-Multiplayer-a (bench) '))
            b = lr.Lock('X4-Multiplayer-b', 'other', root=tmp, poll=0.01, say=said.append)
            with self.assertRaises(TimeoutError):
                b.acquire(deadline=0.0001)
            self.assertTrue(any('held by: X4-Multiplayer-a' in s for s in said))
            again = lr.Lock('X4-Multiplayer-a', 'inner run', root=tmp, say=said.append)
            again.acquire()                          # its own name: already ours, left in place
            self.assertFalse(again.took)
            again.release()
            self.assertTrue((Path(tmp) / 'laptop').exists())
            a.release()
            self.assertFalse((Path(tmp) / 'laptop').exists())
            with b:
                self.assertTrue(b.took)
            self.assertFalse((Path(tmp) / 'laptop').exists())

    def test_a_longer_name_is_not_ours(self):
        with tempfile.TemporaryDirectory() as tmp:
            lr.Lock('X4-Multiplayer-ab', 'x', root=tmp).acquire()
            with self.assertRaises(TimeoutError):
                lr.Lock('X4-Multiplayer-a', 'y', root=tmp, poll=0.01, say=lambda s: None).acquire(deadline=0.0001)


class Driver(unittest.TestCase):
    def test_allow_profiles_passes_the_laptop_profiles(self):
        seen = []

        class FakeRc:
            @staticmethod
            def play_once(repo, overlay, snapshot, lane, name, first_profile, clients=None, solo=None, log=print, timeout=None,
                          allowed=None, until=None):
                seen.append(allowed)
                return 'run'
        lr.allow_profiles(FakeRc, (45850, 45851))
        self.assertEqual(FakeRc.play_once('r', 'o', 's', None, 'n', 0, solo=1), 'run')
        FakeRc.play_once('r', 'o', 's', None, 'n', 4, clients=2, allowed={45855, 45856})
        self.assertEqual(seen, [{45850, 45851}, {45855, 45856}])

    def test_release_check_play_once_signature_matches(self):
        """allow_profiles forwards play_once's arguments by position: the release check's signature must be the one it
        wraps."""
        import inspect
        rc_spec = importlib.util.spec_from_file_location('release_check_sig', ROOT / 'tools/dev/release_check.py')
        rc = importlib.util.module_from_spec(rc_spec)
        rc_spec.loader.exec_module(rc)
        self.assertEqual(list(inspect.signature(rc.play_once).parameters),
                         ['repo', 'overlay', 'snapshot', 'lane', 'name', 'first_profile', 'clients', 'solo', 'log', 'timeout', 'allowed', 'until'])


if __name__ == '__main__':
    unittest.main()
