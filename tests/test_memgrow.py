"""tools/dev/memgrow.py: its plans, the Lua form, the address-space summary, the slopes and the MEMORY row parser
(pure functions; nothing here reads a process)."""
import importlib.util
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
spec = importlib.util.spec_from_file_location('memgrow', ROOT / 'tools/dev/memgrow.py')
memgrow = importlib.util.module_from_spec(spec)
spec.loader.exec_module(memgrow)


class PlanTests(unittest.TestCase):
    def test_map_plan_knows_the_map_flies_and_opens_the_map_far_out(self):
        one, two = memgrow.plan('map')
        self.assertEqual(two, [])
        ops = [row[1] for row in one]
        self.assertEqual(ops, ['ui_raw', 'input', 'ap_obj', 'menu_open', 'map_zoom', 'map_zoom'])
        self.assertEqual(one[-1][2], 3000000)
        self.assertEqual([r[0] for r in one], sorted(r[0] for r in one))

    def test_pair_plans_give_slot_two_its_own_rows_without_the_md_step(self):
        one, two = memgrow.plan('map2')
        self.assertTrue(any(r[1] == 'ui_raw' for r in one))
        self.assertFalse(any(r[1] == 'ui_raw' for r in two))
        one, two = memgrow.plan('fly2')
        self.assertEqual([r for r in one if r[1] == 'ap_obj'][0][2], memgrow.WHARF)
        self.assertEqual([r for r in two if r[1] == 'ap_obj'][0][2], memgrow.FAR2)

    def test_still_and_at_rest_plans(self):
        self.assertEqual(memgrow.plan('still'), [[], []])
        self.assertFalse(any(r[1] == 'ap_obj' for r in memgrow.plan('mapstill')[0]))
        self.assertFalse(any(r[1] == 'menu_open' for r in memgrow.plan('fly')[0]))

    def test_lua_form(self):
        self.assertEqual(memgrow.lua([[1, 'a\'b', None, True, 2.5], []]), "{{1,'a\\'b',nil,true,2.5},{}}")


class SummaryTests(unittest.TestCase):
    def test_summary_sums_by_kind_and_size_class(self):
        allocs = {0x1000: [4096, memgrow.MEM_PRIVATE], 0x2000: [32 << 20, memgrow.MEM_PRIVATE], 0x3000: [100 << 20, memgrow.MEM_PRIVATE],
                  0x4000: [2 << 30, memgrow.MEM_PRIVATE], 0x5000: [8192, memgrow.MEM_MAPPED], 0x6000: [65536, memgrow.MEM_IMAGE]}
        s = memgrow.summary(allocs)
        self.assertEqual(s['p_lt1m'], 4096)
        self.assertEqual(s['p_1m_64m'], 32 << 20)
        self.assertEqual(s['p_64m_1g'], 100 << 20)
        self.assertEqual(s['p_ge1g'], 2 << 30)
        self.assertEqual((s['mapped'], s['image'], s['p_count']), (8192, 65536, 4))
        self.assertEqual(s['top'][0], ['4000', 2 << 30])

    def test_slope_is_bytes_per_second(self):
        rows = [{'t': t, 'private': 1000 + 5 * t} for t in range(0, 100, 10)]
        self.assertAlmostEqual(memgrow.slope(rows, 'private', 0, 100), 5.0)
        self.assertIsNone(memgrow.slope(rows[:2], 'private', 0, 100))


class RowsTests(unittest.TestCase):
    def test_memory_rows_are_read_from_a_client_log(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / 'x4ls-c1.log'
            log.write_text('[=ERROR=] 1.0 [X4LAN] NATIVE_GATE MEMORY tick=300 lua_kb=22519 private=10485760000 ws=7000000000 '
                           'peak_ws=7100000000 heap=8700000 heap_n=9 heap_in=1 heap_out=0 virtual=777000000 virtual_n=103\n'
                           'other line\n', encoding='utf-8')
            out = io.StringIO()
            with redirect_stdout(out):
                memgrow.cmd_rows(type('A', (), {'logs': [str(log)]})())
            text = out.getvalue()
            self.assertIn('1 MEMORY rows', text)
            self.assertIn('tick    300', text)
            self.assertIn('lua   22519 KB', text)

    def test_report_leaves_out_the_closing_samples(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / 's.jsonl'
            rows = [{'pid': 1, 't': float(t), 'private': (7 << 30) + t * (1 << 20), 'ws': 1 << 30, 'regions': 1} for t in range(0, 300, 10)]
            rows.append({'pid': 1, 't': 300.0, 'private': 1 << 30, 'ws': 1 << 30, 'regions': 1})   # X4 being closed
            path.write_text('\n'.join(json.dumps(r) for r in rows) + '\n', encoding='utf-8')
            out = io.StringIO()
            with redirect_stdout(out):
                memgrow.cmd_report(type('A', (), {'samples': [str(path)], 'loaded': 6, 'skip': 30, 'top': 5})())
            self.assertIn('+60.0 MB/min', out.getvalue())


class KillLanes(unittest.TestCase):
    """kill_lanes and the sampler take a process by its lanes folder as a whole path component (5 Dec: the bare prefix
    'exe.startswith(lanes)' made a kill aimed at C:/x4ls-lanes stop every run on C:/x4ls-lanes-<anything>)."""

    def test_whole_components_only(self):
        lanes = 'C:/x4ls-lanes'
        x4 = {'name': 'X4.exe', 'exe': 'C:\\x4ls-lanes\\c1\\X4.exe', 'cmdline': ['C:\\x4ls-lanes\\c1\\X4.exe']}
        other = {'name': 'X4.exe', 'exe': 'C:\\x4ls-lanes-x4-a\\c1\\X4.exe', 'cmdline': ['C:\\x4ls-lanes-x4-a\\c1\\X4.exe']}
        host = {'name': 'python.exe', 'exe': 'C:\\py\\python.exe', 'cmdline': ['python', 'tools/x4ls.py', 'play', '--lanes', 'C:/x4ls-lanes']}
        other_host = {'name': 'python.exe', 'exe': 'C:\\py\\python.exe', 'cmdline': ['python', 'x4ls.py', '--lanes', 'C:/x4ls-lanes-x4-a']}
        shell = {'name': 'bash.exe', 'exe': 'C:\\git\\bash.exe', 'cmdline': ['bash', '-c', 'ls C:/x4ls-lanes']}
        self.assertTrue(memgrow.lanes_process(x4, lanes))
        self.assertFalse(memgrow.lanes_process(other, lanes))
        self.assertTrue(memgrow.lanes_process(host, lanes))
        self.assertFalse(memgrow.lanes_process(host, lanes, x4_only=True))
        self.assertFalse(memgrow.lanes_process(other_host, lanes))
        self.assertFalse(memgrow.lanes_process(shell, lanes))                      # no python: never the launcher
        self.assertTrue(memgrow.lanes_process(other, 'c:\\x4ls-lanes-x4-a\\', x4_only=True))
        self.assertFalse(memgrow.lanes_process({'name': None, 'exe': None, 'cmdline': None}, lanes))


if __name__ == '__main__':
    unittest.main()
