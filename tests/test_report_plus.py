"""The desync report that can be replayed (docs/NETPLAY.md "What a desync report needs to be replayed"): summary.json in
every report (src/lockstep/launcher/reportsummary.py: X4 build, size and SHA-256, DLCs, language, the session's
switches and config block, the base save's SHA-256, joins, resyncs, the step rate before the split), and the analyst's
GAME SUMMARY (tools/dev/fetch_reports.py game / summary: BUILDS DIFFER, ...). Made-up files only."""
import hashlib
import importlib.util
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
sys.path.insert(0, str(ROOT / 'tests'))
from lockstep.launcher import report, reportsummary  # noqa: E402
from test_report import write  # noqa: E402

spec = importlib.util.spec_from_file_location('fetch_reports', ROOT / 'tools/dev/fetch_reports.py')
fetch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fetch)


def machine_cache(local, build='9.00 HF1', number=900542, size=71_000_000, dlcs=None):
    data = {'schema': 1, 'collected': '2026-12-15T20:00:00Z',
            'x4': {'found': True, 'exe_build': {'name': build, 'number': number, 'steam': 20000001},
                   'exe_size': size, 'exe_sha256': hashlib.sha256(build.encode()).hexdigest(), 'steam_build': 20000001,
                   'dlcs': dlcs if dlcs is not None else {'ego_dlc_split': '700', 'ego_dlc_terran': '700'},
                   'extensions': [{'id': 'some_mod', 'name': 'Some mod', 'version': '120', 'enabled': 'true'}]},
            'mod': {'release': '0.27.0', 'gate_sha256': 'f' * 64}}
    write(Path(local) / 'machine.json', json.dumps(data))


def inside(path, name):
    with zipfile.ZipFile(path) as z:
        return z.read(name).decode('utf-8')


class Summary(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def game(self, slot, build='9.00 HF1', size=71_000_000, host=False):
        local = self.root / f'pc{slot}' / '.local'
        machine_cache(local, build, size=size)
        run = local / 'runs' / f'20261215-200000-lobby{slot}'
        write(run / 'launcher.log', f'the game starts in direct mode, player {slot} of 2\n'
                                    'resync: the host pressed Resync at step 4000\n')
        if host:
            write(run / 'relay.log', 'NATIVE_GATE PLAN epoch=1 k=4 lag=0 pilot_delay=6\n'
                                     'NATIVE_GATE RELAY JOIN absent=none slot=2 tick=1200\n'
                                     'NATIVE_GATE PACE ticks=1800 from=1800 steps_per_s=29.8 p50_ms=33 slips=1/0\n'
                                     'NATIVE_GATE PACE ticks=1800 from=3600 steps_per_s=24.1 p50_ms=40 slips=9/2\n'
                                     'NATIVE_GATE HITCH tick=4900 gap_ms=820 kind=every held_by=1,2\n'
                                     'NATIVE_GATE HITCH tick=200 gap_ms=600 kind=slot held_by=2\n'
                                     'NATIVE_GATE PACE ticks=1800 from=5400 steps_per_s=30 p50_ms=33 slips=0/0\n')
        log = write(run.parent.parent / 'live' / f'engine-output-{slot}.log',
                    "[General] Language: 44\ngamestart 'x4ep1_gamestart_tutorial1' started in 1.2 (1)\n"
                    '[X4LAN] PACE tick=4800 steps=30\n[X4LAN] PACE tick=5400 steps=29\n')
        overlay = self.root / f'pc{slot}' / 'session' / 'overlay'
        write(overlay / 'ui/config.lua.append', 'X4LAN_CONFIG.native_gate_tick_dynamic = true\n'
                                                 'X4LAN_CONFIG.token = "@X4LANE_TOKEN@"\n')
        save = write(self.root / f'pc{slot}' / 'session' / 'session-save.xml.gz', b'\x1f\x8b same base save', binary=True)
        sources = report.Sources(local=local, runs=local / 'runs', current=run,
                                 live=((f'client{slot}/engine-output.log', log),), session=(overlay, save))
        return sources

    def part(self, slot, **kw):
        sources = self.game(slot, **kw)
        out = self.root / f'p{slot}.zip'
        report.collect_desync(sources, out, {'release': '0.27.0', 'game': 'g1', 'slot': slot, 'kind': 'desync',
                                             'source': 'client', 'sync_view': {'digests': '1:aa,2:bb'}},
                              report.Scrubber(), 5000, 1)
        return out

    def test_every_desync_part_carries_the_summary(self):
        out = self.part(1, host=True)
        found = json.loads(inside(out, 'summary.json'))
        self.assertEqual(found['x4']['build'], '9.00 HF1')
        self.assertEqual(found['x4']['exe_size'], 71_000_000)
        self.assertEqual(len(found['x4']['exe_sha256']), 64)
        self.assertEqual(found['x4']['dlcs'], {'ego_dlc_split': '700', 'ego_dlc_terran': '700'})
        self.assertEqual(found['x4']['extensions'], {'some_mod': '120'})
        self.assertEqual(found['x4']['language'], '44')
        self.assertEqual(found['desync']['first_step'], 5000)
        self.assertEqual(found['desync']['digests'], '1:aa,2:bb')
        self.assertEqual(found['session']['base_save']['sha256'], hashlib.sha256(b'\x1f\x8b same base save').hexdigest())
        self.assertEqual(found['mod']['config_sha256'],
                         hashlib.sha256((self.root / 'pc1/session/overlay/ui/config.lua.append').read_bytes()).hexdigest())
        self.assertIn('slot=2 tick=1200', found['session']['joins'][0])
        self.assertIn('Resync at step 4000', found['session']['resyncs'][0])
        self.assertEqual([row.split('from=')[1][:4] for row in found['timing']['relay_pace']], ['1800', '3600'])
        self.assertEqual(len(found['timing']['hitches']), 1)          # only those within 1800 steps before the split
        self.assertIn('tick=4800', found['timing']['client_pace'])
        self.assertIn('native_gate_tick_dynamic', inside(out, 'session/config.lua.append'))   # the switches' values

    def test_the_game_end_report_has_it_too(self):
        sources = self.game(2)
        out = self.root / 'end.zip'
        report.collect(sources, out, {'release': '0.27.0', 'game': 'g1', 'slot': 2, 'kind': 'ended'}, report.Scrubber())
        found = json.loads(inside(out, 'summary.json'))
        self.assertEqual(found['kind'], 'ended')
        self.assertIsNone(found['desync'])

    def test_builds_differ(self):
        one = reportsummary.make({}, {'slot': 1})
        self.assertEqual(reportsummary.differences({1: one}), [])
        a = json.loads(inside(self.part(1, host=True), 'summary.json'))
        b = json.loads(inside(self.part(2, build='9.00', size=70_000_000), 'summary.json'))
        words = [word for word, _values in reportsummary.differences({1: a, 2: b})]
        self.assertIn('BUILDS DIFFER', words)
        self.assertNotIn('DLCS DIFFER', words)
        self.assertNotIn('BASE SAVES DIFFER', words)
        same = reportsummary.game_lines({1: a, 2: json.loads(inside(self.part(2), 'summary.json'))})
        self.assertIn('same builds', same[-1])

    def test_the_game_extensions_are_the_views_not_the_x4_folders(self):
        # 18 Dec (a players' desync game): a joiner's X4 folder held another version of a mod and one more extension
        # than the host's; the summary named only the folders' lists. The game's X4 loads its view's extensions (the
        # launcher's row): those are compared apart from the installed ones.
        from lockstep.launcher import netlobby
        rows = {}
        for slot, names in ((1, 'ego_dlc_split, x4_lan_lab'), (2, 'ego_dlc_split, x4_lan_lab'), (3, 'ego_dlc_split, x4_lan_lab, some_mod')):
            run = self.root / f'run{slot}'
            write(run / 'launcher.log', netlobby.GAME_EXTENSIONS_ROW + 'ego_dlc_split\n' + netlobby.GAME_EXTENSIONS_ROW + names + '\n')
            rows[slot] = reportsummary.make({}, {'slot': slot}, run=run)
        self.assertEqual(rows[3]['session']['extensions'], ['ego_dlc_split', 'x4_lan_lab', 'some_mod'])
        self.assertEqual(reportsummary.differences({1: rows[1], 2: rows[2]}), [])
        found = dict(reportsummary.differences(rows))
        self.assertEqual(sorted(found['GAME EXTENSIONS DIFFER']), [1, 2, 3])
        installed = [{'x4': {'extensions': {'some_mod': v}}} for v in ('1', '2')]   # the summary's form (x4_of)
        words = [w for w, _ in reportsummary.differences({1: dict(rows[1], **installed[0]), 2: dict(rows[2], **installed[1])})]
        self.assertEqual(words, ['INSTALLED EXTENSIONS DIFFER'])

    def test_fetch_prints_the_game_summary_first(self):
        folders = []
        for slot, build in ((1, '9.00 HF1'), (2, '9.00')):
            folder = self.root / f'R-AAA{slot}'
            write(folder / 'meta.json', json.dumps({'code': folder.name, 'slot': slot, 'kind': 'desync'}))
            zipped = self.part(slot, build=build, host=slot == 1)
            with zipfile.ZipFile(zipped) as z:
                z.extractall(folder / 'files')
            folders.append(folder)
        lines = []
        fetch.main(['summary', *map(str, folders)], out=lines.append)
        self.assertEqual(lines[0], '== GAME SUMMARY')
        self.assertTrue(any(line.startswith('BUILDS DIFFER') for line in lines), lines)
        shown = []
        fetch.summary(folders[0], out=shown.append)
        self.assertTrue(any(line.startswith('X4 9.00 HF1') for line in shown), shown)


if __name__ == '__main__':
    unittest.main()
