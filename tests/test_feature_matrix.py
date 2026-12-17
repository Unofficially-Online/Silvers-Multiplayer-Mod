"""Synthetic feature-matrix verdicts. Only local temporary reports are used."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'dev'))
import feature_matrix as matrix


class MatrixResults(unittest.TestCase):
    def test_talk_cell_and_both_players(self):
        talk = next(c for c in matrix.CELLS if c[0] == 'B1')
        self.assertIn("Trader's Corner", talk[2])
        checks = [(name, 'ok', '', 1) for name in talk[4]]
        results = matrix.cell_result(talk, 'DONE', checks, 'sample')
        self.assertEqual(results[1]['result'], 'PASS')
        self.assertEqual(results[2]['result'], 'FAIL')
        checks.append(('in sync', 'FAIL', 'different state', None))
        self.assertEqual(matrix.cell_result(talk, 'DONE', checks, 'sample')[1]['result'], 'FAIL')

    def test_pair_merge_keeps_latest_result_per_player(self):
        with tempfile.TemporaryDirectory() as tmp:
            folders = [Path(tmp) / name for name in ('a', 'b')]
            players = [{'1': {'result': 'FAIL', 'run': 'talk-103000'}},
                       {'1': {'result': 'PASS', 'run': 'talk-101500'}, '2': {'result': 'PASS', 'run': 'talk-101500'}}]
            for folder, scores in zip(folders, players):
                folder.mkdir()
                (folder / 'results.json').write_text(json.dumps({'cells': {'B1': scores}, 'runs': {'talk': 1}}))
            for order in (folders, folders[::-1]):
                merged = matrix.merge_results(order)
                self.assertEqual(merged['cells']['B1'], {'1': players[0]['1'], '2': players[1]['2']})
                self.assertEqual(set(merged['runs']), {'a:talk', 'b:talk'})

    def test_gate_requires_all_scheduled_players_and_reports_failures_first(self):
        cells = {}
        for ids, kind in matrix.GATE_JOBS:
            for key in ids.split(','):
                cid = key + ('i' if kind == 'input' else '')
                if cid not in matrix.GATE_MAIN:
                    cells[cid] = {'1': {'result': 'PASS'}, '2': {'result': 'PASS'}}
        results = dict(label='sample', release='test', commit='abc', cells=cells, runs={})
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            def verdict():
                return matrix.gate_verdict(results, Path(tmp), io.StringIO(), 'second')
            self.assertEqual(verdict(), 0)
            del cells['B1']['2']
            self.assertEqual(verdict(), 2)
            cells['B1']['2'] = {'result': 'RIG'}
            self.assertEqual(verdict(), 2)
            for bad in ('FAIL', 'ERROR'):
                cells['A1']['1'] = {'result': bad}
                self.assertEqual(verdict(), 1)


class TalkInputPlan(unittest.TestCase):
    def test_the_plan_holds_the_input_requests_and_the_plain_talk_keeps_its_chain(self):
        # OnFootTalk.plan names OnFootTalk.chain: talkinput's plan must carry its own chain (the window click, the key)
        import argparse
        import action_tests as at
        import feature_matrix_scenarios as fs
        fs.register(at)
        scenario = at.SCENARIOS['talkinput']
        p = argparse.ArgumentParser()
        scenario.options(p)
        plan = repr(scenario.plan(p.parse_args([])))
        self.assertIn('fmrq_wclick_talk', plan)
        self.assertIn('fmrq_key1_choice', plan)
        p = argparse.ArgumentParser()
        at.OnFootTalk.options(p)
        self.assertNotIn('fmrq_', repr(at.OnFootTalk.plan(p.parse_args([]))))
