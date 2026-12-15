"""tools/dev/laptop_run.py: its pure parts (paths, the task XML, the command lines it writes, the release_check and x4ls
arguments, the parsers of a job's output and samples, the laptop lock). No ssh, no laptop, no X4."""
import base64
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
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
        # the launcher: client k takes ALL_PROFILES[(first + k - 1) % len(ALL_PROFILES)]
        for solo in (1, 2, 3):
            first = lr.first_profile_for((45850, 45851), solo)
            self.assertEqual(lr.ALL_PROFILES[(first + solo - 1) % len(lr.ALL_PROFILES)], 45850)

    def test_a_joiner_of_slot_k_takes_its_slots_first_profile(self):
        # x4ls join --slot K runs client K (t2, 5 Dec: a slot-3 joiner on big-d took 45859, the closed big-e's)
        self.assertEqual(lr.join_slot(['join', '--relay', '127.0.0.1:1', '--slot', '3', '--window', '6']), 3)
        self.assertIsNone(lr.join_slot(['play', '--clients', '3']))
        self.assertIsNone(lr.join_slot(['join', '--relay', '127.0.0.1:1']))
        self.assertIsNone(lr.join_slot(['join', '--slot']))
        # the job's profile K, or its last past them: client 3 on big-d's second; client 2 beside its host keeps the second
        for profiles, slot, want in (((45857, 45858), 3, 45858), ((45855, 45856), 2, 45856), ((45857,), 3, 45857)):
            first = lr.first_profile_for(lr.job_profiles(profiles, slot), slot)
            self.assertEqual(lr.ALL_PROFILES[(first + slot - 1) % len(lr.ALL_PROFILES)], want)

    def test_the_runner_and_the_launcher_list_the_same_profiles(self):
        launcher = (Path(lr.__file__).resolve().parents[2] / 'src/lockstep/launcher/profile.py').read_text(encoding='utf-8')
        self.assertEqual(lr.tree_profile_list(launcher), lr.ALL_PROFILES)
        release = (Path(lr.__file__).resolve().parent / 'release_check.py').read_text(encoding='utf-8')
        self.assertEqual(lr.tree_profile_list(release.replace('PROFILE_IDS =', 'ALL_PROFILES =')), lr.ALL_PROFILES)

    def test_the_driver_rechecks_against_the_trees_list(self):
        old = 'x = 1\nALL_PROFILES = (45850, 45851, 45853, 45854, 45855, 45856, 45857, 45858)\n'
        new = 'ALL_PROFILES = (45850, 45851, 45853, 45854, 45855, 45856, 45857, 45858, 45859, 45860, 45861, 45862)\n'
        self.assertEqual(lr.tree_profile_list(old), (45850, 45851, 45853, 45854, 45855, 45856, 45857, 45858))
        self.assertIsNone(lr.tree_profile_list('nothing here'))
        self.assertEqual(lr.tree_first_profile((45857, 45858), None, old), (6, 8))
        self.assertEqual(lr.tree_first_profile((45861, 45862), None, new), (10, 12))
        # a solo client 3 on the first profile wraps over the tree's own length: 8 in an older tree, 12 in a newer one
        self.assertEqual(lr.tree_first_profile((45850, 45851), 3, old), (6, 8))
        self.assertEqual(lr.tree_first_profile((45850, 45851), 3, new), (10, 12))
        # an older tree on a slot of the longer list: refused (its launcher would clamp the index onto another slot)
        with self.assertRaises(SystemExit) as refused:
            lr.tree_first_profile((45859, 45860), None, old)
        self.assertIn('45859, 45860', str(refused.exception))
        with self.assertRaises(SystemExit):
            lr.tree_first_profile((45850, 45851), None, 'no list')
        with self.assertRaises(ValueError):
            lr.first_profile_for((45850, 45851, 45854))     # three that do not follow each other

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
        # x4ls join names its run folder <time>-join<k> (3 Dec: a fetch of the bare time failed)
        self.assertEqual(lr.run_dirs('played: C:\\x4mp\\t\\repo\\.local\\runs\\20261203-163035-join2\n'
                                     '"run_dir": "C:\\x4mp\\t\\repo\\.local\\runs\\20261203-163035-join2",'),
                         ['C:\\x4mp\\t\\repo\\.local\\runs\\20261203-163035-join2'])

    def test_primary_display(self):
        self.assertEqual(lr.primary_display([{'device': '\\\\.\\DISPLAY2', 'primary': False}, {'device': '\\\\.\\DISPLAY1', 'primary': True}]), 1)
        self.assertEqual(lr.primary_display([{'device': 'odd', 'primary': True}]), 0)
        self.assertEqual(lr.primary_display(None), 0)

    def test_foreign_x4(self):
        procs = [{'pid': 1, 'cmd': '"C:\\x4ls-lanes-bench\\c1\\X4.exe" -personalfolderid 45850'},
                 {'pid': 2, 'cmd': '"C:\\Program Files (x86)\\Steam\\steamapps\\common\\X4 Foundations\\X4.exe"'},
                 {'pid': 3, 'cmd': None}]
        self.assertEqual([p['pid'] for p in lr.foreign_x4(procs, ['C:/x4ls-lanes-bench', 'C:\\x4mp\\rk22'])], [2, 3])
        # another job's lanes that merely begin with ours are foreign (5 Dec: bare prefixes)
        procs.append({'pid': 4, 'cmd': '"C:\\x4ls-lanes-bench-2\\c1\\X4.exe" -personalfolderid 45851'})
        self.assertEqual([p['pid'] for p in lr.foreign_x4(procs, ['C:/x4ls-lanes-bench'])], [2, 3, 4])

    def test_names_folder_takes_whole_components_only(self):
        """5 Dec: a kill aimed at a bare path prefix stops every run whose lanes begin with it."""
        self.assertTrue(lr.names_folder('C:\\x4ls-lanes\\c1\\X4.exe', 'C:/x4ls-lanes'))
        self.assertTrue(lr.names_folder('"C:\\X4LS-LANES" --x', 'c:\\x4ls-lanes\\'))
        self.assertTrue(lr.names_folder('py x4ls.py play --lanes C:/x4ls-lanes', 'C:\\x4ls-lanes'))
        self.assertTrue(lr.names_folder("--lanes 'C:\\x4ls-lanes'", 'C:\\x4ls-lanes'))
        self.assertFalse(lr.names_folder('C:\\x4ls-lanes-x4-a\\c1\\X4.exe', 'C:\\x4ls-lanes'))
        self.assertFalse(lr.names_folder('C:\\x4ls-lanes2\\c1\\X4.exe', 'C:\\x4ls-lanes'))
        self.assertTrue(lr.names_folder('C:\\x4ls-lanes-x4-a\\c1 C:\\x4ls-lanes\\c2', 'C:\\x4ls-lanes'))   # a later naming counts
        self.assertFalse(lr.names_folder('anything', ''))
        self.assertFalse(lr.names_folder(None, 'C:\\x4ls-lanes'))

    def test_the_stop_script_matches_whole_components(self):
        import re
        script = lr.stop_script(['C:\\x4ls-lanes-big-a', 'C:\\x4mp\\t\\jobs\\*-big-a*', None])
        self.assertIn('-match', script)
        self.assertNotIn('-like', script)
        lanes, jobs = lr.ps_folder_pattern('C:\\x4ls-lanes-big-a'), lr.ps_folder_pattern('C:\\x4mp\\t\\jobs\\*-big-a*')
        self.assertIn("'" + lanes.replace("'", "''") + "'", script)
        self.assertTrue(re.search(lanes, '"C:\\x4ls-lanes-big-a\\c1\\X4.exe" -personalfolderid 45850'))
        self.assertTrue(re.search(lanes, 'python x4ls.py play --lanes c:/X4LS-LANES-BIG-A'.replace('/', '\\')))
        self.assertFalse(re.search(lanes, '"C:\\x4ls-lanes-big-a-2\\c1\\X4.exe"'))          # the slot's next lanes
        self.assertTrue(re.search(jobs, 'remote C:\\x4mp\\t\\jobs\\play-2c-20261205-041334-big-aleave0254\\job.json'))
        self.assertFalse(re.search(jobs, 'remote C:\\x4mp\\t\\jobs\\play-2c-20261205-041334-big-b\\job.json'))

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
            # another job of this runner (another process) under the same name: not ours, it waits (7 Dec)
            (Path(tmp) / 'laptop' / 'owner.txt').write_text('X4-Multiplayer-a (bench) 2026-12-07 16:40:11 [laptop_run pid 1]\n', encoding='utf-8')
            other_job = lr.Lock('X4-Multiplayer-a', 'second job', root=tmp, poll=0.01, say=said.append)
            with self.assertRaises(TimeoutError):
                other_job.acquire(deadline=0.0001)
            (Path(tmp) / 'laptop' / 'owner.txt').write_text('X4-Multiplayer-a (taken by hand)\n', encoding='utf-8')
            by_hand = lr.Lock('X4-Multiplayer-a', 'run', root=tmp, say=said.append)
            by_hand.acquire()                        # taken by hand under its name: ours
            self.assertFalse(by_hand.took)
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


MACHINES = json.dumps({'big': {'host': 'u@big', 'game': 'C:\\x4-900-pinned', 'shared': True, 'onedrive': 'leave', 'memory_floor_gb': 5,
                               'slots': {'big-a': {'profiles': '45850,45851'}, 'big-b': {'profiles': '45853,45854'},
                                         'big-c': {'profiles': '45855,45856', 'lanes': 'D:\\lanes-c'}}}})


class Machines(unittest.TestCase):
    def test_client_config_for_every_client(self):
        cfg = {'client_config': 'texturequality=low,ssao=0'}
        env = lr.client_config_env(cfg, {'X4LS_FIRST_PROFILE': '8'}, keys={'nosound'})
        self.assertEqual(env['X4LS_FIRST_PROFILE'], '8')
        parts = env['X4LS_CLIENT_CONFIG'].split(';')
        self.assertEqual(len(parts), lr.CLIENT_CONFIG_MAX)
        self.assertEqual(parts[0], '1:texturequality=low,ssao=0')
        self.assertEqual(parts[-1], '12:texturequality=low,ssao=0')
        # the launcher's own parser reads it for every client
        sys.path.insert(0, str(ROOT / 'src'))
        from lockstep.launcher import profile
        self.assertEqual(profile.client_settings(env['X4LS_CLIENT_CONFIG'], 11), [('texturequality', 'low'), ('ssao', '0')])
        # the job's own X4LS_CLIENT_CONFIG wins; no client_config: nothing added
        self.assertEqual(lr.client_config_env(cfg, {'X4LS_CLIENT_CONFIG': '2:gamma=1.1'})['X4LS_CLIENT_CONFIG'], '2:gamma=1.1')
        self.assertEqual(lr.client_config_env({}, {'A': '1'}), {'A': '1'})

    def test_probe_profiles_widens_a_pushed_overlay(self):
        sys.path.insert(0, str(ROOT / 'src'))
        from lockstep.launcher import extension
        import hashlib
        with tempfile.TemporaryDirectory() as tmp:
            overlay = Path(tmp) / 'overlay'
            (overlay / 'ui').mkdir(parents=True)
            probe = overlay / 'ui' / 'native_gate_probe.lua'
            probe.write_bytes(b"local a=1\r\nlocal disposable={['45841']=true,['45858']=true}\r\nassert(disposable[p])\r\n")
            (overlay / 'ui.xml.files').write_text('x', encoding='utf-8')
            (overlay / 'ui' / 'config.lua.append').write_text('y', encoding='utf-8')
            sums = {str(p.relative_to(overlay)).replace('\\', '/'): hashlib.sha256(p.read_bytes()).hexdigest()
                    for p in overlay.rglob('*') if p.is_file()}
            (overlay / 'x4lane-manifest.json').write_text(json.dumps(sums), encoding='utf-8')
            extension.verify_overlay(overlay)
            self.assertEqual(lr.probe_profiles(overlay, (45858, 45859, 45860)), ['45859', '45860'])
            self.assertEqual(probe.read_bytes(), b"local a=1\r\nlocal disposable={['45841']=true,['45858']=true,['45859']=true,"
                                                 b"['45860']=true}\r\nassert(disposable[p])\r\n")
            extension.verify_overlay(overlay)                           # the manifest follows
            self.assertEqual(lr.probe_profiles(overlay, (45859, 45860)), [])      # already listed: untouched
            self.assertEqual(lr.probe_profiles(Path(tmp) / 'none', (45859,)), [])

    def test_gpu_memory_budget_for_every_client(self):
        cfg = {'gpu_memory_mb': 1536}
        self.assertEqual(lr.client_config_env(cfg, {})['X4LS_GPU_MEMORY_MB'], '1536')
        self.assertEqual(lr.client_config_env(cfg, {'X4LS_GPU_MEMORY_MB': '2:2048'})['X4LS_GPU_MEMORY_MB'], '2:2048')
        self.assertNotIn('X4LS_GPU_MEMORY_MB', lr.client_config_env({}, {}))

    def test_env_items_take_x4ls_names_and_the_replay_switch(self):
        self.assertEqual(lr.env_items(['X4LS_OWN_PROFILE=C:/x4mp/own', 'X4LAN_REPLAY_INPUTS=1']),
                         {'X4LS_OWN_PROFILE': 'C:/x4mp/own', 'X4LAN_REPLAY_INPUTS': '1'})
        for item in ('PATH=C:/x', 'X4LS_NO_VALUE', 'X4LAN_OTHER=1'):
            with self.assertRaises(SystemExit):
                lr.env_items([item])

    def test_vram_need(self):
        facts = {'vram_gb': 14.5, 'vram_pid': {'1': 3.0, '2': 0.5}, 'x4': [{'pid': 1}, {'pid': 2}]}
        # 14.5 in use, of which 3.5 by the two X4; counted at 3.0 and 2.0 (the one still loading at its share): 16.0,
        # plus two X4 at 2.0: 20.0
        self.assertIsNone(lr.vram_need(facts, 2, 20.0, 2.0, 2.0))
        why = lr.vram_need(facts, 2, 19.9, 2.0, 2.0)
        self.assertIn('20.0 GB', why)
        self.assertIn('above 19.9 GB', why)
        self.assertIsNotNone(lr.vram_need(facts, 2, 20.0, 2.0, 4.5))      # an older tree's X4 count as whole ones
        self.assertIsNone(lr.vram_need({'x4': [{'pid': 1}]}, 8, 1.0, 2.0, 2.0))   # no counters there: no wait

    def test_client_config_refuses_what_the_simulation_reads(self):
        keys = lr.session_config_keys()
        self.assertIn('nosound', keys)
        self.assertIn('effectdistance', keys)
        self.assertNotIn('texturequality', keys)
        for setting in ('nosound=true', 'effectdistance=0.1', 'autosave=true'):
            with self.assertRaises(SystemExit):
                lr.client_config_env({'client_config': 'texturequality=low,' + setting}, {})

    def test_the_launcher_hook_widens_an_older_trees_other_clients(self):
        # 3 Dec: X4 on 45863/45864 (slots added later) stopped every older tree's play ("X4 is running; close it
        # first"). The driver's sitecustomize makes any launcher profile id a launcher client in the tree's session
        # module when it is imported; tried here on a stand-in package (the real module of this process stays as it is).
        import importlib.util
        # the hook widens the real launcher session module at once when this process imported it already (its TARGET
        # before the stand-in is set): keep that module's own function, put back below (a later test reads its signature)
        real = sys.modules.get('lockstep.launcher.session')
        real_other = getattr(real, 'other_clients', None)
        with tempfile.TemporaryDirectory() as tmp:
            hook_dir = Path(tmp) / 'pyhook'
            with mock.patch.dict(lr.os.environ, {'PYTHONPATH': 'C:/older'}):
                self.assertEqual(lr.install_launcher_hook(hook_dir, load=False), hook_dir)
                self.assertEqual(lr.os.environ['PYTHONPATH'], str(hook_dir) + lr.os.pathsep + 'C:/older')
            spec = importlib.util.spec_from_file_location('x4mp_hook_under_test', hook_dir / 'sitecustomize.py')
            hook = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(hook)
            try:
                hook.TARGET = 'x4mpstandin.launcher.session'
                hook.commands = lambda: {1: r'"C:\x4ls-lanes-pc2-g\c1\X4.exe" -personalfolderid 45863 -skipintro',
                                         2: r'"C:\Steam\X4.exe"', 3: '"X4.exe" -personalfolderid 12345'}
                package = Path(tmp) / 'pkg' / 'x4mpstandin' / 'launcher'
                package.mkdir(parents=True)
                (package.parent / '__init__.py').write_text('', encoding='utf-8')
                (package / '__init__.py').write_text('', encoding='utf-8')
                (package / 'session.py').write_text(
                    'def other_clients(timeout=None):\n    return [(1, False), (2, False), (3, False), (4, True)]\n\n\n'
                    'def play():\n    return other_clients()\n', encoding='utf-8')
                sys.path.insert(0, str(Path(tmp) / 'pkg'))
                import x4mpstandin.launcher.session as standin
                expect = [(1, True), (2, False), (3, False), (4, True)]   # 45863: ours; a plain X4 and 12345: not
                self.assertEqual(standin.other_clients(), expect)
                self.assertEqual(standin.play(), expect)                 # the module's own callers see it too
                hook.widen(standin)                                      # once only
                self.assertEqual(standin.other_clients(), expect)
            finally:
                sys.meta_path[:] = [f for f in sys.meta_path if getattr(f, '__module__', '') != 'x4mp_hook_under_test']
                sys.path[:] = [p for p in sys.path if p != str(Path(tmp) / 'pkg')]
                for name in [n for n in sys.modules if n.startswith('x4mpstandin')]:
                    del sys.modules[name]
                if real_other is not None:
                    real.other_clients = real_other

    def test_beside_on_a_shared_machine(self):
        self.assertEqual(lr.beside_env({'shared': True}, {'A': '1'}), {'A': '1', 'X4LS_BESIDE': '1'})
        self.assertEqual(lr.beside_env({'shared': True}, {'X4LS_BESIDE': '0'}), {'X4LS_BESIDE': '0'})
        self.assertEqual(lr.beside_env({}, {'A': '1'}), {'A': '1'})

    def test_with_size(self):
        self.assertEqual(lr.with_size(['play', '--clients', '2'], '960x540'), ['play', '--clients', '2', '--size', '960x540'])
        self.assertEqual(lr.with_size(['join', '--relay', 'r', '--', 'x'], '960x540'), ['join', '--relay', 'r', '--size', '960x540', '--', 'x'])
        self.assertEqual(lr.with_size(['play', '--size', '1280x720'], '960x540'), ['play', '--size', '1280x720'])
        self.assertEqual(lr.with_size(['doctor'], '960x540'), ['doctor'])
        self.assertEqual(lr.with_size(['play'], ''), ['play'])

    """--machine/--slot (3 Dec): the laptop built in, other test PCs from ~/.x4mp/machines.json, slots as locks."""

    def test_the_laptop_is_built_in(self):
        cfg = lr.machine_config('laptop', text='', laptop_host='me@laptop')
        self.assertEqual((cfg['host'], cfg['lanes'], cfg['profiles'], cfg['onedrive'], cfg['shared']),
                         ('me@laptop', lr.LANES, lr.PROFILES, 'stop', False))
        self.assertEqual(lr.slot_settings(cfg, None), (['laptop'], lr.PROFILES, lr.LANES))

    def test_another_machine_needs_an_entry(self):
        with self.assertRaises(SystemExit):
            lr.machine_config('nowhere', text=MACHINES)
        cfg = lr.machine_config('big', text=MACHINES)
        self.assertEqual((cfg['host'], cfg['root'], cfg['game'], cfg['onedrive'], cfg['memory_floor_gb']),
                         ('u@big', lr.REMOTE_ROOT, 'C:\\x4-900-pinned', 'leave', 5))

    def test_slots_lock_profile_and_lanes(self):
        cfg = lr.machine_config('big', text=MACHINES)
        self.assertEqual(lr.slot_settings(cfg, 'big-a'), (['big-a'], (45850, 45851), 'C:\\x4ls-lanes-big-a'))
        self.assertEqual(lr.slot_settings(cfg, 'big-c'), (['big-c'], (45855, 45856), 'D:\\lanes-c'))
        # two slots: their profiles in a row, the first slot's lanes
        self.assertEqual(lr.slot_settings(cfg, 'big-a,big-b'), (['big-a', 'big-b'], (45850, 45851, 45853, 45854), 'C:\\x4ls-lanes-big-a'))
        self.assertEqual(lr.first_profile_for(lr.slot_settings(cfg, 'big-b,big-c')[1]), 2)
        with self.assertRaises(ValueError):
            lr.slot_settings(cfg, 'big-b,big-a')                 # not in the launcher's order
        with self.assertRaises(ValueError):
            lr.slot_settings(cfg, 'big-a,big-c')                 # a gap (45853, 45854 between)
        with self.assertRaises(SystemExit):
            lr.slot_settings(cfg, 'big-z')
        with self.assertRaises(SystemExit):
            lr.slot_settings(cfg, None)                          # a job on a machine with slots names one
        self.assertEqual(lr.slot_settings(cfg, None, job=False), ([], (), None))

    def test_resolve_fills_what_the_caller_left_out(self):
        import argparse
        args = argparse.Namespace(machine='big', slot='big-b', host=None, root=None, lanes=None, profiles=None, onedrive=None,
                                  memory_floor_gb=None)
        lr.resolve_machine(args, text=MACHINES)
        self.assertEqual((args.host, args.lanes, args.profiles, args.onedrive, args.memory_floor_gb, args.locks, args.game),
                         ('u@big', 'C:\\x4ls-lanes-big-b', (45853, 45854), 'leave', 5.0, ['big-b'], 'C:\\x4-900-pinned'))
        args = argparse.Namespace(machine='big', slot='big-b', host='x@y', root=None, lanes='C:\\mine', profiles='45855,45856',
                                  onedrive='stop', memory_floor_gb=2.0)
        lr.resolve_machine(args, text=MACHINES)
        self.assertEqual((args.host, args.lanes, args.profiles, args.onedrive, args.memory_floor_gb), ('x@y', 'C:\\mine', (45855, 45856), 'stop', 2.0))
        args = argparse.Namespace(machine='big', slot='big-a', host=None, root=None, lanes=None, game='C:\\x4-hotfix-634655')
        self.assertEqual(lr.resolve_machine(args, text=MACHINES).game, 'C:\\x4-hotfix-634655')    # --game names another build
        args = argparse.Namespace(machine='big', host=None, root=None, lanes=None)            # push, doctor: no slot
        lr.resolve_machine(args, text=MACHINES)
        self.assertEqual(args.locks, [])

    def test_with_game(self):
        self.assertEqual(lr.with_game(['play', '--clients', '2'], 'C:\\g'), ['play', '--clients', '2', '--game', 'C:\\g'])
        self.assertEqual(lr.with_game(['play', '--game', 'D:\\x', '--clients', '2'], 'C:\\g'), ['play', '--game', 'D:\\x', '--clients', '2'])
        self.assertEqual(lr.with_game(['play', '--clients', '2', '--', '--latency-jitter-ms', '80'], 'C:\\g'),
                         ['play', '--clients', '2', '--game', 'C:\\g', '--', '--latency-jitter-ms', '80'])
        self.assertEqual(lr.with_game(['clean'], 'C:\\g'), ['clean'])
        self.assertEqual(lr.with_game(['play'], ''), ['play'])
        self.assertEqual(lr.with_game(['join', '--slot', '2'], 'C:\\g', 'C:\\l'), ['join', '--slot', '2', '--game', 'C:\\g', '--lanes', 'C:\\l'])
        self.assertEqual(lr.with_game(['join', '--lanes', 'D:\\l'], '', 'C:\\l'), ['join', '--lanes', 'D:\\l'])
        self.assertEqual(lr.with_game(['doctor'], 'C:\\g', 'C:\\l'), ['doctor', '--game', 'C:\\g'])

    def test_a_shared_machine_tolerates_other_slots(self):
        procs = [{'pid': 1, 'cmd': '"C:\\x4ls-lanes-big-a\\c1\\X4.exe"'}, {'pid': 2, 'cmd': '"C:\\x4ls-lanes-big-b\\c2\\X4.exe"'},
                 {'pid': 3, 'cmd': '"C:\\x4-900-pinned\\X4.exe"'}]
        self.assertEqual([p['pid'] for p in lr.foreign_x4(procs, ['C:\\x4ls-lanes-big-a'])], [2, 3])
        self.assertEqual([p['pid'] for p in lr.foreign_x4(procs, ['C:\\x4ls-lanes-big-a'], shared=True)], [3])

    def test_tree_busy_names_the_drivers_of_this_tree(self):
        drivers = [{'pid': 1, 'cmd': 'C:\\x4mp\\venv-bench\\Scripts\\python.exe -u C:\\x4mp\\rk22\\laptop_run.py remote --job C:\\x4mp\\rk22\\jobs\\a'},
                   {'pid': 2, 'cmd': 'C:\\x4mp\\venv-bench\\Scripts\\python.exe -u C:\\x4mp\\rk22-b\\laptop_run.py remote --job C:\\x4mp\\rk22-b\\jobs\\b'}]
        self.assertEqual([d['pid'] for d in lr.tree_busy(drivers, 'C:\\x4mp\\rk22')], [1])
        self.assertEqual(lr.tree_busy(drivers, 'C:/x4mp/rk23'), [])
        self.assertEqual(lr.tree_busy(None, 'C:\\x4mp\\rk22'), [])
        self.assertIn('laptop_run\\.py.* remote ', lr.FACTS_PS)

    def test_mute_marks_and_script(self):
        self.assertEqual(lr.mute_marks(['C:/x4ls-lanes-big-a/', None, 'C:\\X4MP\\n']), 'c:\\x4ls-lanes-big-a;c:\\x4mp\\n')
        self.assertIn('SetMute(true', lr.MUTE_PS)
        self.assertIn('$Parent', lr.MUTE_PS)                # it ends with its driver
        self.assertNotIn('SetMasterVolume(0', lr.MUTE_PS)   # muted, not turned down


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



class Rescue(unittest.TestCase):
    """A job stopped from here (over its time, or interrupted): its clients' logs from their profiles into its run folder
    before the profiles are used again (4 Dec: an empbomb run over its 15 minutes lost all three clients' logs)."""
    OUT = ('21:07:10 driver: x4ls in C:\\x4mp\\t\\repo, session None\n'
           'client 1: own X4 settings (X4LS_CLIENT_CONFIG, test) texturequality=low\n'
           'client 1: pid 8396, profile 45850, view C:\\x4ls-lanes-pc2-a\\c1\n'
           'client 1: released 1 instance mutex handle(s)\n'
           'client 2: pid 12544, profile 45851, view C:\\x4ls-lanes-pc2-a\\c2\n'
           'client 3: pid 2080, profile 45853, view C:\\x4ls-lanes-pc2-a\\c3\n'
           'tick 9651 (game 5.4 min, 0.43x real time), in sync\n')

    def test_the_clients_profiles_are_read_from_the_jobs_output(self):
        self.assertEqual(lr.client_profiles(self.OUT), [(1, 45850), (2, 45851), (3, 45853)])
        self.assertEqual(lr.client_profiles('play: 3 clients, relay ticks 14441\n'), [])   # no X4 started: nothing to rescue
        self.assertEqual(lr.client_profiles(''), [])

    def test_the_script_copies_only_and_names_the_run_in_the_jobs_output(self):
        text = lr.rescue_script('C:\\x4mp\\t\\jobs\\j', 'C:\\x4mp\\t\\repo\\.local\\runs', [(1, 45850), (3, 45853)])
        self.assertIn("$job = 'C:\\x4mp\\t\\jobs\\j'; $runs = 'C:\\x4mp\\t\\repo\\.local\\runs'", text)
        self.assertIn("@('1:45850', '3:45853')", text)
        self.assertIn("('x4ls-c' + $k + '.log')", text)
        self.assertIn('"engine-output.log"', text)
        self.assertIn('Add-Content -LiteralPath (Join-Path $job "out.log")', text)
        self.assertIn("GetFolderPath('MyDocuments')", text)
        self.assertNotIn('Remove-Item', text)
        self.assertNotIn('Move-Item', text)

    @unittest.skipUnless(sys.platform == 'win32', 'Windows PowerShell: Windows only')
    def test_the_script_in_powershell_on_synthetic_profiles(self):
        """The script as the test PC runs it, on folders of this test only (never a real X4 profile): the newest run since
        the job's folder gets each client's log as engine-output.log, the crash note and census records; an older run and
        another profile's files are left alone; the lines go to the job's out.log."""
        import os
        import time
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            docs, runs = tmp / 'profiles', tmp / 'repo' / '.local' / 'runs'   # the tree's runs, as the fetch reads them
            (runs / '20261204-200000').mkdir(parents=True)            # an older run
            old = time.time() - 3600
            os.utime(runs / '20261204-200000', (old, old))
            time.sleep(0.05)
            job = tmp / 'jobs' / 'j'
            job.mkdir(parents=True)
            (job / 'out.log').write_text('started\n', encoding='utf-8')
            time.sleep(0.05)
            run = runs / '20261204-210711'
            run.mkdir()
            for k, prof in ((1, 45850), (2, 45851)):
                (docs / str(prof)).mkdir(parents=True)
                (docs / str(prof) / ('x4ls-c%d.log' % k)).write_text('client %d log\n' % k, encoding='utf-8')
            (docs / '45850' / 'x4lan-census-0.txt').write_text('census\n', encoding='utf-8')
            (docs / '45851' / 'x4lan-crash.txt').write_text('CRASH\n', encoding='utf-8')
            (docs / '45851' / 'x4ls-c7.log').write_text('another lane\n', encoding='utf-8')
            (docs / '45853').mkdir()                                   # client 3: no log written
            script = lr.rescue_script(str(job), str(runs), [(1, 45850), (2, 45851), (3, 45853)], docs=str(docs))
            script = "$ErrorActionPreference = 'Stop'\n" + script
            out = subprocess.run(['powershell', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-EncodedCommand',
                                  base64.b64encode(script.encode('utf-16-le')).decode('ascii')],
                                 capture_output=True, text=True, timeout=120)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertIn('rescue: run ' + str(run), out.stdout)
            self.assertEqual((run / 'client1' / 'engine-output.log').read_text(encoding='utf-8'), 'client 1 log\n')
            self.assertEqual((run / 'client2' / 'engine-output.log').read_text(encoding='utf-8'), 'client 2 log\n')
            self.assertTrue((run / 'client1' / 'x4lan-census-0.txt').is_file())
            self.assertTrue((run / 'client2' / 'x4lan-crash.txt').is_file())
            self.assertFalse((run / 'client2' / 'x4ls-c7.log').exists())
            self.assertFalse((run / 'client3' / 'engine-output.log').exists())
            self.assertIn('rescue: client3 (profile 45853): nothing there', out.stdout)
            self.assertEqual(list((runs / '20261204-200000').iterdir()), [])
            self.assertTrue((docs / '45850' / 'x4ls-c1.log').is_file())   # copies only
            self.assertEqual(lr.run_dirs((job / 'out.log').read_text(encoding='utf-8')), [str(run)])

    def test_a_stop_with_the_job_folder_rescues_after_the_processes_and_before_the_clean(self):
        calls = []

        class R:
            @staticmethod
            def ps(script, **k):
                calls.append('rescue' if 'rescue:' in script else 'stop' if 'Stop-Process' in script else 'ps')
                return ''

            @staticmethod
            def ssh(command, **k):
                calls.append('clean' if 'x4ls.py clean' in command else 'ssh')
                return ''

        laptop = object.__new__(lr.Laptop)
        laptop.args = mock.Mock(cfg={}, lanes='C:\\x4ls-lanes-pc2-a', locks=['pc2-a'])
        laptop.base, laptop.python, laptop.r = 'C:\\x4mp\\t', 'py', R
        laptop.facts = lambda: {'drivers': []}
        laptop.job_text = self.OUT
        laptop.stop('C:\\x4mp\\t\\jobs\\j')
        self.assertEqual(calls, ['stop', 'rescue', 'clean'])
        calls.clear()
        laptop.stop()                                                  # the stop command: no job, nothing to rescue
        self.assertEqual(calls, ['stop', 'clean'])
        calls.clear()
        laptop.job_text = 'play: 3 clients\n'                          # stopped before its X4 started
        laptop.stop('C:\\x4mp\\t\\jobs\\j')
        self.assertEqual(calls, ['stop', 'clean'])


if __name__ == '__main__':
    unittest.main()
