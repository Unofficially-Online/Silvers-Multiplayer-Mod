"""tools/dev/render_parity.py (the differential render test) without X4: its plans, the rows it reads, the metrics, the
noise rule and the verdict; the rp_look op under LuaJIT with a mocked game; the gate module's registration."""
import gzip
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
spec = importlib.util.spec_from_file_location('render_parity', ROOT / 'tools/dev/render_parity.py')
rp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rp)

IDS = {rp.STATION: '0000000000023396', rp.BELT: '0000000000019208'}


class Plans(unittest.TestCase):
    def test_shared_rows_are_in_every_plan_at_the_same_ticks(self):
        for viewer, players in ((1, 2), (2, 2), (3, 3)):
            plans = rp.plans(viewer, players, IDS)
            self.assertEqual(len(plans), players)
            shared = [[r for r in plan if r[1] in ('slot_near', 'friendly', 'hostile', 'dock_kit', 'rp_field')] for plan in plans]
            for other in shared[1:]:
                self.assertEqual(other, shared[0])
            # the others 60 km to the side at every spot (beside the viewer at the duet), never the viewer itself
            near = [r for r in shared[0] if r[1] == 'slot_near']
            self.assertEqual(len(near), len(rp.STAGES) * (players - 1))
            self.assertTrue(all(r[2] != viewer and r[3] == viewer for r in near))
            for stage in rp.STAGES:
                rows = [r for r in near if stage['at'] < r[0] < stage['at'] + 10]
                self.assertEqual(len(rows), players - 1)
                if 'beside' in stage:
                    self.assertEqual(sorted(abs(r[4]) for r in rows), sorted(stage['beside'] * (1 + i // 2) for i in range(players - 1)))
                else:
                    self.assertTrue(all(abs(r[4]) >= rp.FAR for r in rows))
            for k, plan in enumerate(plans, 1):
                self.assertEqual(plan, sorted(plan, key=lambda e: e[0]))
                self.assertIn([120, 'input_local', 'action', rp.A_TOGGLE_HUD, 0], plan)    # every client's HUD off
                gotos = [r for r in plan if r[1] in ('rp_goto', 'goto_obj')]
                docks = [r for r in plan if r[1] == 'dock_station']
                if k == viewer:
                    self.assertEqual([r[2] for r in gotos], [IDS[s['to']] for s in rp.STAGES] + [IDS[rp.STATION]])
                    self.assertEqual(len(docks), 1)
                else:
                    self.assertEqual(gotos + docks, [])

    def test_the_fixtures_are_made_ahead_of_the_viewer(self):
        plan = rp.plans(2, 2, IDS)[0]
        carrier = [r for r in plan if r[1] == 'friendly'][0]
        self.assertEqual(carrier[2:6], [2, 'Parity Carrier', 'terran', 'ship_ter_xl_carrier_01_a_macro'])
        self.assertEqual(carrier[7], 0)                    # no pilot: it stays where it is made
        battle = [r for r in plan if r[1] == 'hostile']
        self.assertEqual({r[2] for r in battle}, {2})
        self.assertEqual({r[4] for r in battle}, {'terran', 'xenon'})
        self.assertTrue(all(r[10] == 60 for r in battle))  # the viewer's hull floored

    def test_same_spots_on_the_same_ticks_for_every_viewer(self):
        def own(viewer, players):
            plan = rp.plans(viewer, players, IDS)[viewer - 1]
            return [r for r in plan if r[1] in ('rp_goto', 'goto_obj', 'input', 'dock_station', 'rp_look')]
        self.assertEqual(own(1, 2), own(2, 2))
        self.assertEqual(own(1, 2), own(3, 3))

    def test_readings_and_shots_keep_out_of_the_world_captures(self):
        plan = rp.plans(1, 2, IDS)[0]
        looks = [r for r in plan if r[1] == 'rp_look' and r[2] != 'end']
        for stage in rp.STAGES:
            ticks = [r[0] for r in looks if r[2].split('-s')[0] == stage['name']]
            self.assertEqual(len(ticks), 2 * len(range(rp.LOOK_FROM, rp.LOOK_TO + 1, rp.LOOK_EVERY)))
            for capture in (1760, 3560):
                self.assertFalse(min(ticks) - 30 <= capture <= max(ticks) + 30, (stage['name'], capture))
            shots = sorted({r[2] for r in looks if r[2].startswith(stage['name'] + '-s')})
            self.assertEqual(shots, [stage['name'] + '-s1', stage['name'] + '-s2'])
        # every placement before the next spot's readings; the run's end reading after everything else
        self.assertEqual(plan[-1][1:3], ['rp_look', 'end'])

    def test_the_foot_spot_runs_after_the_docking(self):
        plan = rp.plans(1, 2, IDS)[0]
        dock = [r for r in plan if r[1] == 'dock_station'][0]
        inner = dock[4]
        self.assertEqual(inner[0], [rp.FOOT['get_up'], 'input', 'action', rp.A_GET_UP, 0])
        looks = [r for r in inner if r[1] == 'rp_look']
        self.assertEqual(looks[0][:3], [rp.FOOT_LOOK, 'rp_look', 'foot'])
        self.assertEqual(looks[-1][2], 'end')
        self.assertGreater(looks[0][0], rp.FOOT['back'] + rp.FOOT['walk'])
        self.assertTrue(all(r[0] < dock[3] for r in inner))     # within the dock step's limit
        self.assertIn('lua', dir(rp.rc))
        text = rp.rc.lua(rp.plans(1, 2, IDS))
        self.assertTrue(text.startswith('{{{30,'))


class Rows(unittest.TestCase):
    A = ','.join(['0'] * rp.STAT_SPLIT)

    def line(self, tick, label, part, words, place='ship'):
        head = '[=ERROR=] 12.5 [X4LAN] UI_REPLAY_SCRIPT tick=%d op=rp_look ok=true result=stage=%s ' % (tick, label)
        if part:
            return head + 'b=' + ','.join('%x' % w for w in words) + ' scope=1'
        return head + 'place=%s pos=1.0,2.0,3.0 rot=0.00,10.00,0.00 sector=cluster_101_sector001_macro a=%s scope=1' % (
            place, ','.join('%x' % w for w in words))

    def test_top_level_and_docked_rows(self):
        lines = [self.line(700, 'station-s1', 0, [1, 2, 3]), self.line(701, 'station-s1', 1, [4, 5]),
                 '[X4LAN] UI_REPLAY_SCRIPT tick=4000 op=dock_station ok=true result=docked | docked+520 rp_look ok=true stage=foot '
                 'place=foot pos=4.0,5.0,6.0 rot=1.00,2.00,3.00 sector=x a=a,b | docked+530 input ok=true x scope=1',
                 '[X4LAN] UI_REPLAY_SCRIPT tick=4100 op=rp_look ok=true result=stage=end place=ship a=- scope=1']
        rows = rp.look_rows(lines)
        self.assertEqual([(r[0], r[1], r[2], r[3]) for r in rows], [(700, 'station', 1, 0), (701, 'station', 1, 1), (4000, 'foot', 0, 0), (4100, 'end', 0, 0)])
        self.assertEqual(rows[0][4]['words'], [1, 2, 3])
        self.assertEqual(rows[0][4]['pos'], '1.0,2.0,3.0')
        self.assertEqual(rows[1][4]['words'], [4, 5])
        self.assertEqual(rows[2][4]['place'], 'foot')
        self.assertEqual(rows[2][4]['words'], [10, 11])
        self.assertIsNone(rows[3][4]['words'])           # no answer of the gate (an older DLL)

    def test_sound_rows(self):
        census = ('n=5 play=3 s2=1 s3=2 bad=0 cls=1,1,0.5,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1 '
                  'v=wpn_pulse:3:0:20:3d7b2:0.4000:0.500:1.000:1.000:0.000:1:812;ui_click:2:0:2:0:0.1000:1.000:1.000:1.000:0.000:0:-1')
        lines = ['[X4LAN] UI_REPLAY_SCRIPT tick=702 op=rp_sound ok=true result=stage=station ' + census + ' scope=1',
                 '[X4LAN] UI_REPLAY_SCRIPT tick=4000 op=dock_station ok=true result=docked | docked+522 rp_sound ok=true stage=foot '
                 'n=1 play=0 s2=0 s3=0 bad=0 cls=1 v= | docked+530 input ok=true x scope=1',
                 '[X4LAN] UI_REPLAY_SCRIPT tick=732 op=rp_sound ok=true result=stage=station v=- scope=1']
        rows = rp.sound_rows(lines)
        self.assertEqual([(r[0], r[1]) for r in rows], [(702, 'station'), (4000, 'foot'), (732, 'station')])
        first = rows[0][2]
        self.assertEqual((first['n'], first['play'], first['s2'], first['s3'], first['bad']), (5, 3, 1, 2, 0))
        self.assertEqual(len(first['cls']), 21)
        self.assertEqual(first['v'][0]['name'], 'wpn_pulse')
        self.assertEqual((first['v'][0]['dim'], first['v'][0]['filter'], first['v'][0]['gain'], first['v'][0]['d']), (3, 1, 0.4, 812.0))
        self.assertEqual(first['v'][1]['d'], -1.0)
        self.assertEqual(rows[1][2]['v'], [])
        self.assertNotIn('play', rows[2][2])                 # no answer of the gate

    def test_counters_per_frame(self):
        looks = [(100, 's', 0, 0, {'words': [0, 10]}), (130, 's', 0, 0, {'words': [60, 10]}), (160, 's', 0, 0, {'words': [150, 10]}),
                 (101, 's', 0, 1, {'words': [5]}), (131, 's', 0, 1, {'words': [5]}), (161, 's', 0, 1, {'words': [5]})]
        frames = [(90, 1000), (190, 1200)]                # two frames a tick
        got = rp.stage_counters(looks, frames)
        lod = got[rp.stat_name(0)]
        self.assertAlmostEqual(lod[0], (60 / 60 + 90 / 60) / 2)
        self.assertEqual(lod[2], 2)
        self.assertAlmostEqual(got[rp.stat_name(1)][0], 0.0)
        self.assertEqual(rp.stat_name(1), 'lod_pick')
        self.assertEqual(rp.stat_name(2), 'draw_entry')
        self.assertEqual(rp.stat_name(rp.STAT_SPLIT), rp.stat_name(38))
        self.assertEqual(rp.stat_name((0x6adfd28 - rp.STAT_BASE) // 4), 'effect_tried')
        per_tick = rp.stage_counters(looks, [])
        self.assertAlmostEqual(per_tick[rp.stat_name(0)][0], (2 + 3) / 2)

    def test_frames_from_render_display(self):
        lines = ['[X4LAN] RENDER_DISPLAY tick=600 camera=extrapolate motion=extrapolate armed=1 sample_us=1/2/3 frames=1234 step_frames=600 render_frames=634 x=1']
        self.assertEqual(rp.frame_rows(lines), [(600, 1234)])
        self.assertEqual(rp.frames_at([(0, 0), (100, 200)], 50), 100)
        self.assertIsNone(rp.frames_at([(0, 0)], 50))

    def test_codes_to_ids_from_a_save(self):
        with tempfile.TemporaryDirectory() as d:
            save = Path(d) / 'session' / 'session-save.xml.gz'
            save.parent.mkdir()
            with gzip.open(save, 'wt', encoding='utf-8') as f:
                f.write('<savegame>\n<component class="station" macro="station_gen_factory_base_01_macro" connection="space" code="DDI-907" owner="terran" level="1" id="[0x19208]">\n'
                        '<component class="station" macro="station_ter_tradestation_base_01_macro" connection="space" code="IDJ-703" owner="terran" level="1" id="[0x23396]">\n')
            old = rp.WORK
            rp.WORK = Path(d) / 'work'
            try:
                self.assertEqual(rp.codes_to_ids(save), IDS)
                self.assertTrue(list((Path(d) / 'work/ids').glob('*.json')))
                self.assertEqual(rp.codes_to_ids(save), IDS)          # from the kept answer
                with self.assertRaises(SystemExit):
                    rp.codes_to_ids(save, ('IDJ-703', 'XXX-000'))
            finally:
                rp.WORK = old


class RunData(unittest.TestCase):
    def test_a_run_folder_gives_the_spots_counters_fields_and_audio(self):
        with tempfile.TemporaryDirectory() as d:
            client = Path(d) / 'client1'
            client.mkdir()
            rows = []
            for i, tick in enumerate(range(650, 951, 30)):
                rows.append('[X4LAN] UI_REPLAY_SCRIPT tick=%d op=rp_look ok=true result=stage=station place=ship pos=1.0,2.0,3.0 '
                            'rot=0.00,0.00,0.00 sector=s a=0,%x scope=1' % (tick, 100 * i))
                rows.append('[X4LAN] UI_REPLAY_SCRIPT tick=%d op=rp_look ok=true result=stage=station b=%x scope=1' % (tick + 1, 7 * i))
            rows += ['[X4LAN] RENDER_DISPLAY tick=620 camera=x frames=1000 step_frames=1', '[X4LAN] RENDER_DISPLAY tick=980 frames=1720 step_frames=1',
                     '[X4LAN] RP_FIELD slot=1 stage=station ship=AB-1 sector=macro.x metres=20000 asteroids=12 near=3 time=99']
            (client / 'x4ls-c1.log').write_text('\n'.join(rows) + '\n', encoding='latin-1')

            class FakeWatch:
                shots = []
                audio = [(0, 700, {1: 0.1}), (0, 800, {1: 0.3}), (0, 2000, {1: 0.9})]
            data = rp.run_data(Path(d), FakeWatch(), 1, 2)
            station = data['clients']['1']['stages']['station']
            self.assertEqual(station['ticks'], [650, 951])
            self.assertTrue(station['per_frame'])
            self.assertAlmostEqual(station['counters']['lod_pick'][0], 100 / 60)     # 100 a reading, two frames a tick
            self.assertAlmostEqual(station['counters'][rp.stat_name(rp.STAT_SPLIT)][0], 7 / 60)
            self.assertEqual(station['pose']['pos'], '1.0,2.0,3.0')
            self.assertEqual(data['clients']['1']['fields']['station'], {'slot': 1, 'asteroids': 12, 'near': 3})
            self.assertEqual(data['audio'], {'1': {'station': [0.1, 0.3]}})          # the sample at tick 2000 is no spot's


class Duet(unittest.TestCase):
    def data(self, peaks1, peaks2, sounds=None):
        data = run_data(1, 2, 80.0, {}, [])
        data['clients']['1']['stages']['duet']['ticks'] = [3090, 3391]
        data['audio_samples'] = [[0, 3100 + i, {'1': a, '2': b}] for i, (a, b) in enumerate(zip(peaks1, peaks2))]
        data['audio_samples'].append([0, 5000, {'1': 0.9, '2': 0.001}])           # outside the spot
        if sounds:
            for k, rows in sounds.items():
                data['clients'].setdefault(k, {})['sounds'] = rows
        return data

    def test_pairs_of_one_moment(self):
        pairs = rp.duet_pairs(self.data([0.2, 0.4, 0.1] * 10, [0.1, 0.2, 0.05] * 10))
        a, b, diff, se, n = pairs['2']
        self.assertEqual(n, 30)
        self.assertAlmostEqual(diff, 20 * __import__('math').log10(0.5))   # half the peak at every moment: -6 dB
        self.assertLess(se, 1e-9)
        self.assertEqual(rp.duet_pairs(self.data([0.2] * 3, [0.2] * 3)), {})       # too few samples
        self.assertEqual(rp.duet_pairs(dict(self.data([0.2] * 9, [0.2] * 9), viewer=5)), {})   # no spot of the viewer

    def test_the_report_checks_the_duet_and_the_census(self):
        voice = lambda name, g, d: {'name': name, 'dim': 3, 'mode': 0, 'flags': '20', 'emitter': '1', 'gain': g, 'att': 1.0, 'vol': 1.0,
                                    'var': 1.0, 'fade': 0.0, 'filter': 0, 'p': d, 'eff': g, 'd': d}
        census = lambda g, cls=1.0: {'n': 3, 'play': 2, 's2': 0, 's3': 2, 'bad': 0, 'cls': [cls] * 21, 'v': [voice('wpn', g, 900.0), voice('expl', g / 2, 1200.0)]}
        with tempfile.TemporaryDirectory() as d:
            same = self.data([0.2, 0.3] * 10, [0.21, 0.29] * 10,
                             {'1': [[3110, 'duet', census(0.4)], [3140, 'duet', census(0.4)], [700, 'station', census(0.1)]],
                              '2': [[3110, 'duet', census(0.38)], [700, 'station', census(0.1)]]})
            (Path(d) / 'run-A.json').write_text(json.dumps(same))
            rep, _ = rp.report(d)
            self.assertIn('duet A: client 2 beside client 1', rep.text())
            self.assertEqual(rep.failed, 0, rep.text())
            self.assertIn('census A duet client 1 (viewer): voices 2.0 (3D 2.0), listed gain 0.600; wpn x1.0 g=0.400 d=900', rep.text())
            quiet = self.data([0.2, 0.3] * 10, [0.05, 0.07] * 10,
                              {'1': [[700, 'station', census(0.1)]], '2': [[700, 'station', census(0.1, cls=0.5)]]})
            (Path(d) / 'run-A.json').write_text(json.dumps(quiet))
            rep, _ = rp.report(d)
            self.assertEqual(rep.failed, 2, rep.text())           # the duet and the class volumes
            self.assertIn('every client the same class volumes', rep.text())

    def test_voices_heard_by_both(self):
        voice = lambda name, em, g, d: {'name': name, 'dim': 3, 'mode': 0, 'flags': '20', 'emitter': em, 'gain': g, 'att': 1.0,
                                        'vol': 1.0, 'var': 1.0, 'fade': 0.0, 'filter': 0, 'p': d, 'eff': g, 'd': d}
        census = lambda *v: {'n': len(v), 'play': len(v), 's2': 0, 's3': len(v), 'bad': 0, 'cls': [1.0] * 21, 'v': list(v)}
        data = self.data([0.2] * 10, [0.2] * 10, {
            '1': [[3110, 'duet', census(voice('wpn', 'a1', 0.4, 900.0), voice('expl', 'b2', 0.2, 1200.0), voice('hit', 'c3', 0.1, 500.0))]],
            '2': [[3110, 'duet', census(voice('wpn', 'a1', 0.1, 905.0), voice('expl', 'b2', 0.05, 1190.0))],
                  [3140, 'duet', census(voice('wpn', 'a9', 0.3, 800.0))]]})      # a reading client 1 has not: left out
        m = rp.duet_voices(data)['2']
        self.assertEqual(m['matched'], 2)
        self.assertAlmostEqual(m['db'], 20 * __import__('math').log10(0.25))       # a quarter of the gain: -12 dB
        self.assertEqual(m['only1'], {'hit': 1})
        self.assertEqual(m['onlyk'], {})
        self.assertIn(m['dist'], (5.0, -10.0))

    def test_plans_put_the_others_beside(self):
        duet = [s for s in rp.STAGES if s['name'] == 'duet'][0]
        plan = rp.plans(1, 3, IDS)[0]
        near = [r for r in plan if r[1] == 'slot_near' and duet['at'] < r[0] < duet['at'] + 10]
        self.assertEqual([(r[2], r[4]) for r in near], [(2, duet['beside']), (3, -duet['beside'])])
        sounds = [r for r in plan if r[1] == 'rp_sound' and r[2] == 'duet']
        self.assertEqual(len(sounds), len(range(rp.LOOK_FROM, rp.LOOK_TO + 1, rp.LOOK_EVERY)))
        self.assertIn('duet', rp.CHAOS)


class Samples(unittest.TestCase):
    def test_outside_samples_give_a_spot_its_counters(self):
        words = lambda v: [0] + [v] + [0] * (rp.STAT_WORDS - 2)       # lod_pick only
        data = {'run_dir': 'C:/runs/20261202-010412', 'render_samples': []}
        for bucket in range(20, 35):                                   # ticks 600..1050
            data['render_samples'].append({'client': 2, 'bucket': bucket, 'n': 30, 'mean': words(40 + bucket % 2), 'max': words(90)})
        got = rp.sampled_counters(data, 2, (690, 991))
        self.assertEqual(got['lod_pick'][2], 10)                      # the buckets inside 690..991: 23..32
        self.assertAlmostEqual(got['lod_pick peak'][0], 90)
        self.assertAlmostEqual(got['lod_pick'][0], sum(40 + b % 2 for b in range(23, 33)) / 10)
        self.assertEqual(rp.sampled_counters(data, 1, (690, 991)), {})
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / 's.jsonl'
            path.write_text('\n'.join(json.dumps(dict(r, run='20261202-010412')) for r in data['render_samples']) +
                            '\n' + json.dumps({'run': 'other', 'client': 2, 'bucket': 1, 'n': 9, 'mean': words(1), 'max': words(1)}) + '\nnot json\n')
            fresh = {'run_dir': data['run_dir']}
            self.assertEqual(rp.attach_samples(fresh, path), 15)
            self.assertEqual(len(fresh['render_samples']), 15)

    def test_the_report_uses_the_samples(self):
        words = lambda v: [0] + [v] + [0] * (rp.STAT_WORDS - 2)
        with tempfile.TemporaryDirectory() as d:
            for which, viewer, lod in (('A', 1, 300), ('B', 2, 120)):
                data = run_data(viewer, 2, 80.0, {}, [0.2] * 30)
                for stage in data['clients'][str(viewer)]['stages'].values():
                    stage['ticks'] = [600, 1000]
                data['render_samples'] = [{'client': viewer, 'bucket': b, 'n': 40, 'mean': words(lod // 2), 'max': words(lod)} for b in range(20, 34)]
                (Path(d) / ('run-%s.json' % which)).write_text(json.dumps(data))
            rep, rows = rp.report(d)
            self.assertIn(('station', 'engine sampled lod_pick peak per frame'), {(s, w) for s, w, *_ in rows['B']})
            self.assertIn('lod=300.00', rep.text())


class ShotWindow(unittest.TestCase):
    def test_a_late_shot_is_left_out(self):
        data = run_data(2, 2, 80.0, {}, [])
        data['clients']['2']['stages']['station']['ticks'] = [690, 991]
        shots = [s for s in data['shots'] if s['stage'] == 'station']
        shots[0]['relay_tick'], shots[1]['relay_tick'] = 946, 1052      # live 2 Dec, run B: the second after the warp
        shots[1]['metrics'] = [dict(m, lum_mean=2.1) for m in shots[1]['metrics']]
        self.assertTrue(rp.shot_in_window(data, shots[0]))
        self.assertFalse(rp.shot_in_window(data, shots[1]))
        values = rp.stage_images(data, 2)['station']['values']['lum_mean']
        self.assertEqual(values, [80.0] * 3)

    def test_p1_samples_from_the_control_run(self):
        words = lambda v: [0] + [v] + [0] * (rp.STAT_WORDS - 2)
        with tempfile.TemporaryDirectory() as d:
            for which, viewer, lod, sampled in (('A', 1, 300, False), ('R', 1, 300, True), ('B', 2, 120, True)):
                data = run_data(viewer, 2, 80.0, {}, [0.2] * 30)
                for stage in data['clients'][str(viewer)]['stages'].values():
                    stage['ticks'] = [600, 1000]
                if sampled:
                    data['render_samples'] = [{'client': viewer, 'bucket': b, 'n': 40, 'mean': words(lod // 2), 'max': words(lod)} for b in range(20, 34)]
                (Path(d) / ('run-%s.json' % which)).write_text(json.dumps(data))
            rep, rows = rp.report(d)
            self.assertIn("p1-view's sampled engine counters are run R's", rep.text())
            self.assertIn(('station', 'engine sampled lod_pick peak per frame'), {(s, w) for s, w, *_ in rows['B']})
            self.assertNotIn('outside samples', {w for _, w, *_ in rows['B']})


def picture(path, value, size=(64, 36), dot=None):
    from PIL import Image
    image = Image.new('RGB', size, (value, value, value))
    if dot:
        for x in range(size[0] // 2 - 3, size[0] // 2 + 3):
            for y in range(size[1] // 2 - 3, size[1] // 2 + 3):
                image.putpixel((x, y), dot)
    image.save(path)
    return str(path)


class Metrics(unittest.TestCase):
    def setUp(self):
        try:
            import numpy  # noqa: F401
            import PIL  # noqa: F401
        except ImportError:
            raise unittest.SkipTest('needs numpy and Pillow')

    def test_image_metrics(self):
        with tempfile.TemporaryDirectory() as d:
            flat = rp.image_metrics(picture(Path(d) / 'a.png', 100))
            self.assertAlmostEqual(flat['lum_mean'], 100, places=3)
            self.assertAlmostEqual(flat['lum_sd'], 0, places=3)
            self.assertEqual(flat['detail'], 0)
            self.assertEqual((flat['dark'], flat['bright']), (0.0, 0.0))
            lit = rp.image_metrics(picture(Path(d) / 'b.png', 10, dot=(255, 255, 255)))
            self.assertGreater(lit['mid_lum'], lit['lum_mean'])
            self.assertGreater(lit['bright'], 0)
            self.assertGreater(lit['dark'], 0.9)
            self.assertGreater(lit['mid_detail'], lit['detail'])
            out = rp.pair_picture(Path(d) / 'a.png', Path(d) / 'b.png', Path(d) / 'pair.png')
            from PIL import Image
            self.assertEqual(Image.open(out).size, (128, 72))

    def test_noise_rule(self):
        self.assertEqual(rp.beyond('lum_mean', 100, 101.5, 0, 0, 'station'), (False, 0.03 * 101.5))   # 3% of 101.5
        self.assertTrue(rp.beyond('lum_mean', 100, 90, 0, 0, 'station')[0])
        self.assertFalse(rp.beyond('lum_mean', 100, 90, 4, 4, 'station')[0])                     # 3 x spread 4
        self.assertFalse(rp.beyond('stat', 100, 80, 0, 0, 'battle')[0])                          # the battle's doubled share
        self.assertTrue(rp.beyond('stat', 100, 80, 0, 0, 'station')[0])


def run_data(viewer, players, value, counters, audio, pose='1.0,2.0,3.0', files=None):
    stages = {}
    for s in [st['name'] for st in rp.STAGES] + ['foot']:
        stages[s] = {'counters': counters, 'per_frame': True, 'ticks': [0, 1],
                     'pose': {'place': 'ship', 'pos': pose, 'rot': '0.00,0.00,0.00', 'sector': 'x'}}
    shots = []
    for s in stages:
        for shot in (1, 2):
            metrics = dict(lum_mean=value, lum_sd=20.0, lum_p05=5.0, lum_p50=value, lum_p95=200.0, dark=0.1, bright=0.01,
                           mid_lum=value, mid_detail=4.0, detail=3.0)
            shots.append({'stage': s, 'shot': shot, 'client': viewer, 'metrics': [metrics] * 3, 'files': files or []})
    return {'viewer': viewer, 'players': players, 'run_dir': 'r', 'stops': [], 'in_sync': True,
            'clients': {str(viewer): {'stages': stages, 'gate_answers': True}},
            'shots': shots, 'audio': {str(viewer): {s: audio for s in stages}}}


class Verdict(unittest.TestCase):
    def test_equal_views_pass_and_differences_are_rows(self):
        counters = {'lod_pick': (500.0, 10.0, 10), 'effect_tried': (2.0, 0.5, 10)}
        a = run_data(1, 2, 80.0, counters, [0.2] * 50)
        rows, notes = rp.compare(a, run_data(2, 2, 80.5, counters, [0.2] * 50), 1, 2, ('p1-view', 'p2-view'))
        self.assertEqual(rows, [])
        self.assertTrue(any('audio' in n for n in notes))
        darker = run_data(2, 2, 70.0, {'lod_pick': (300.0, 10.0, 10), 'effect_tried': (2.0, 0.5, 10)}, [0.05] * 50)
        rows, _ = rp.compare(a, darker, 1, 2, ('p1-view', 'p2-view'))
        what = {(s, w) for s, w, *_ in rows}
        self.assertIn(('station', 'picture lum_mean'), what)
        self.assertIn(('field', 'engine lod_pick per frame'), what)
        self.assertIn(('battle', 'audio level dB'), what)
        self.assertNotIn(('station', 'engine effect_tried per frame'), what)

    def test_the_control_run_widens_the_noise(self):
        counters = {'lod_pick': (500.0, 1.0, 10)}
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'run-A.json').write_text(json.dumps(run_data(1, 2, 80.0, counters, [0.2] * 30)))
            (Path(d) / 'run-R.json').write_text(json.dumps(run_data(1, 2, 74.0, counters, [0.2] * 30)))   # p1-view again: 6 apart
            (Path(d) / 'run-B.json').write_text(json.dumps(run_data(2, 2, 70.0, counters, [0.2] * 30)))
            rep, rows = rp.report(d)
            self.assertIn(('station', 'picture lum_mean'), {(s, w) for s, w, *_ in rows['R']})   # the control itself differs
            self.assertNotIn(('station', 'picture lum_mean'), {(s, w) for s, w, *_ in rows['B']})   # 10 < 2 x 6
            self.assertIn('control: p1-view twice', rep.text())
            (Path(d) / 'run-B.json').write_text(json.dumps(run_data(2, 2, 60.0, counters, [0.2] * 30)))
            rep, rows = rp.report(d)
            self.assertIn(('station', 'picture lum_mean'), {(s, w) for s, w, *_ in rows['B']})      # 20 > 2 x 6

    def test_solo_runs_with_their_control(self):
        counters = {'lod_pick': (500.0, 1.0, 10)}
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'run-S1.json').write_text(json.dumps(run_data(1, 2, 80.0, counters, [0.2] * 30)))
            (Path(d) / 'run-SR.json').write_text(json.dumps(run_data(1, 2, 74.0, counters, [0.2] * 30)))   # S1 again: 6 apart
            (Path(d) / 'run-S2.json').write_text(json.dumps(run_data(2, 2, 70.0, counters, [0.2] * 30)))
            rep, rows = rp.report(d)
            self.assertIn('run R: the solo run SR', rep.text())
            self.assertIn('control: p1-view twice', rep.text())
            self.assertNotIn(('station', 'picture lum_mean'), {(s, w) for s, w, *_ in rows['S2']})   # 10 < 2 x 6
        self.assertEqual(rp.RUNS['SR'], (1, 2))
        self.assertIn('SR', rp.SOLO_RUNS)

    def test_a_different_pose_is_a_setup_row(self):
        a = run_data(1, 2, 80.0, {}, [])
        rows, _ = rp.compare(a, run_data(2, 2, 80.0, {}, [], pose='1.0,2.0,90.0'), 1, 2, ('p1-view', 'p2-view'))
        self.assertIn('viewer pose (setup)', {w for _, w, *_ in rows})
        self.assertNotIn(('foot', 'viewer pose (setup)'), {(s, w) for s, w, *_ in rows})   # on foot the place varies

    def test_report_of_a_results_folder(self):
        with tempfile.TemporaryDirectory() as d:
            counters = {'lod_pick': (500.0, 10.0, 10)}
            (Path(d) / 'run-A.json').write_text(json.dumps(run_data(1, 2, 80.0, counters, [0.2] * 30)))
            (Path(d) / 'run-B.json').write_text(json.dumps(run_data(2, 2, 60.0, counters, [0.2] * 30)))
            rep, rows = rp.report(d)
            self.assertEqual(rep.failed, 1)
            self.assertIn('B', rows)
            self.assertTrue((Path(d) / 'report.txt').exists())
            (Path(d) / 'run-B.json').write_text(json.dumps(run_data(2, 2, 80.0, counters, [0.2] * 30)))
            rep, rows = rp.report(d)
            self.assertEqual(rep.failed, 0, rep.text())


class LuaOp(unittest.TestCase):
    """rp_look under LuaJIT with a mocked game and gate."""

    @classmethod
    def setUpClass(cls):
        try:
            from lupa.luajit21 import LuaRuntime
        except ImportError:
            raise unittest.SkipTest('needs lupa (LuaJIT 2.1)')
        cls.Lua = LuaRuntime

    def setUp(self):
        self.L = self.Lua()
        self.L.execute((ROOT / 'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8'))
        self.L.execute(r'''
          asked={}
          env={ConvertStringTo64Bit=function(s) return tostring(s) end,ConvertStringToLuaID=function(s) return 'L'..tostring(s) end,
               GetContextByClass=function(id,class) return 'sector1' end,GetComponentData=function(id,key) return 'cluster_101_sector001_macro' end}
          C={GetPlayerOccupiedShipID=function() return ship end,GetPlayerID=function() return '77ULL' end,
             GetObjectPositionInSector=function(id) return {x=1,y=2.5,z=-3,yaw=math.rad(90),pitch=0,roll=0} end}
          gate={render_stats=function(first,count) asked[#asked+1]=first..'/'..count;return 'a,b' end}
          tools={env=env,C=C,gate=gate}
          RC=X4LAN_RELEASE_CHECK
          ship='5ULL'
        ''')

    def test_parts_and_pose(self):
        text = self.L.eval("RC.render_look(tools,'station-s1',0)")
        self.assertEqual(text, 'stage=station-s1 place=ship pos=1.0,2.5,-3.0 rot=90.00,0.00,0.00 sector=cluster_101_sector001_macro a=a,b')
        self.assertEqual(self.L.eval("RC.render_look(tools,'station',1)"), 'stage=station b=a,b')
        self.assertEqual(self.L.eval("asked[1]"), '0/38')
        self.assertEqual(self.L.eval("asked[2]"), '38/37')
        self.L.execute("ship='0ULL'")
        self.assertIn('place=foot pos=', self.L.eval("RC.render_look(tools,'foot',0)"))
        self.L.execute("gate.render_stats=nil")
        self.assertTrue(self.L.eval("RC.render_look(tools,'x',0)").endswith(' a=-'))
        rows = rp.look_rows(['UI_REPLAY_SCRIPT tick=9 op=rp_look ok=true result=' + self.L.eval("RC.render_look(tools,'x',0)")])
        self.assertIsNone(rows[0][4]['words'])
        self.assertTrue(self.L.eval("X4LAN_RELEASE_CHECK.SCRIPT_OPS.rp_look and X4LAN_RELEASE_CHECK.SCOPED.rp_look"))

    def test_goto_signals_the_look_placement(self):
        self.L.execute("sent={} env.SignalObject=function(...) sent={...} end C.GetPlayerGalaxyID=function() return '9ULL' end "
                       "tools.saved_lua=function(s) return 'S'..s end")
        self.assertEqual(self.L.eval("RC.render_goto(tools,'00ab',{1,-70000,3},{0,-70000,10000})"), 'goto 00ab 1,-70000,3,0,-70000,10000')
        self.assertEqual(self.L.eval("sent[2]"), 'x4lan_goto_look')
        self.assertEqual(self.L.eval("sent[3]"), 'S00ab')
        self.assertEqual(self.L.eval("#sent[4]"), 6)
        self.assertTrue(self.L.eval("X4LAN_RELEASE_CHECK.SCRIPT_OPS.rp_goto"))

    def test_sound_census_with_distances(self):
        self.L.execute("""
          gate.sound_census=function(max) asked_max=max
            return 'n=4 play=2 s2=0 s3=2 bad=0 cls=1,1 v=wpn_a:3:1:20:3d7b2:0.4000:-1000.000:1.000:1.000:0.000:1:806:0.0712;ui:2:0:2:0:0.1000:1.000:1.000:1.000:0.000:0:-1:0.1000' end
          C.GetDistanceBetween=function(a,b) asked_d=a..'/'..b return 812.4 end
        """)
        text = self.L.eval("RC.render_sound(tools,'duet')")
        self.assertEqual(text, 'stage=duet n=4 play=2 s2=0 s3=2 bad=0 cls=1,1 v=wpn_a:3:1:20:3d7b2:0.4000:-1000.000:1.000:1.000:0.000:1:806:0.0712:812;'
                               'ui:2:0:2:0:0.1000:1.000:1.000:1.000:0.000:0:-1:0.1000:-1')
        self.assertEqual(self.L.eval('asked_max'), self.L.eval('RC.SOUND_MAX'))
        self.assertEqual(self.L.eval('asked_d'), '%d/5' % 0x3d7b2)              # the emitter from this player's own ship
        rows = rp.sound_rows(['UI_REPLAY_SCRIPT tick=9 op=rp_sound ok=true result=' + text + ' scope=1'])
        self.assertEqual([v['d'] for v in rows[0][2]['v']], [812.0, -1.0])
        self.assertEqual([(v['p'], v['eff'], v['mode']) for v in rows[0][2]['v']], [(806.0, 0.0712, 1), (-1.0, 0.1, 0)])
        self.L.execute("gate.sound_census=function() return nil end")
        self.assertEqual(self.L.eval("RC.render_sound(tools,'x')"), 'stage=x v=-')
        self.assertTrue(self.L.eval("X4LAN_RELEASE_CHECK.SCRIPT_OPS.rp_sound and X4LAN_RELEASE_CHECK.SCOPED.rp_sound"))

    def test_answers_fit_a_log_line(self):
        self.L.execute("gate.render_stats=function(first,count) local t={} for i=1,count do t[i]='ffffffff' end return table.concat(t,',') end")
        self.assertLess(len(self.L.eval("RC.render_look(tools,'capital-s2',0)")), 480)
        self.assertLess(len(self.L.eval("RC.render_look(tools,'capital-s2',1)")), 480)


class CoreTakesThePlans(unittest.TestCase):
    """The plans of every run go through the replay core's parser (every op known)."""

    def test_every_plan_parses(self):
        try:
            sys.path.insert(0, str(ROOT / 'tests'))
            import test_native_gate_ui_replay as uirep
            lua, _ = uirep.client()
        except unittest.SkipTest:
            raise
        except ImportError:
            raise unittest.SkipTest('needs the ui replay test helpers (lupa)')
        lua.execute('ffi=require("ffi")')
        lua.execute("tools={gate=gate,C={},env={},own_slot=1,slot_id=function(s) return 'ship'..s end,slot_lua=function(s) return 'ship'..s end,"
                    "saved_id=function(s) return 'id'..s end,saved_lua=function(s) return 'lua'..s end}")
        for viewer, players in ((1, 2), (2, 2), (3, 3)):
            for plan in rp.plans(viewer, players, IDS):
                lua.execute('by=X4LAN_UI_REPLAY_CORE.script(%s,0,tools)' % rp.rc.lua(plan))
                # dock_kit is canonical; slot_near, friendly and hostile are canonical by their UI event (each client's MD
                # makes them): both need the row in every plan at the same tick (Plans above)
                self.assertTrue(lua.eval("X4LAN_UI_REPLAY_CORE.CANONICAL['dock_kit']"))
                self.assertTrue(lua.eval('by[%d] ~= nil' % (rp.STAGES[0]['at'] + rp.LOOK_FROM)))   # a reading of the first spot


class Gate(unittest.TestCase):
    def test_module_is_registered_and_read_only(self):
        gate = (ROOT / 'src/native/engine/core/gate.c').read_text(encoding='utf-8', errors='replace')
        self.assertIn('#include "diagnostics/census/render_stats.h"', gate)
        self.assertIn('METHOD(render_stats);', gate)
        module = (ROOT / 'src/native/engine/diagnostics/census/render_stats.h').read_text(encoding='utf-8')
        code = module.split('*/', 1)[1]                    # the code after the header comment: reads only
        for call in ('VirtualProtect', 'WriteProcessMemory', 'memset(', 'install', 'patch'):
            self.assertNotIn(call, code)
        self.assertIn('read_local(X4P(RSTATS_BLOCK)', code)
        self.assertIn('#define RSTATS_WORDS %du' % rp.STAT_WORDS, module)
        self.assertIn('#define RSTATS_BLOCK 0x%xu' % rp.STAT_BASE, module)
        core = (ROOT / 'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertIn('RC.RENDER_SPLIT=%d' % rp.STAT_SPLIT, core)
        tests = (ROOT / 'src/native/engine/core/tests/test_gate.c').read_text(encoding='utf-8', errors='replace')
        self.assertIn('test_render_stats();', tests)
        self.assertIn('test_render_stats_native_image(argv[1]);', tests)

    def test_sound_census_is_registered_and_read_only(self):
        gate = (ROOT / 'src/native/engine/core/gate.c').read_text(encoding='utf-8', errors='replace')
        self.assertIn('#include "diagnostics/census/sound_census.h"', gate)
        self.assertIn('METHOD(sound_census);', gate)
        module = (ROOT / 'src/native/engine/diagnostics/census/sound_census.h').read_text(encoding='utf-8')
        code = module.split('*/', 1)[1]
        for call in ('VirtualProtect', 'WriteProcessMemory', 'pview_cas', 'pnat_swap8', 'install', 'alSource'):
            self.assertNotIn(call, code)
        self.assertIn('accept_ui()', code)
        tests = (ROOT / 'src/native/engine/core/tests/test_gate.c').read_text(encoding='utf-8', errors='replace')
        self.assertIn('test_sound_census();', tests)
        self.assertIn('test_sound_census_native_image(argv[1]);', tests)
        core = (ROOT / 'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertIn('gate.sound_census(RC.SOUND_MAX)', core)


class ReleaseCheck(unittest.TestCase):
    def test_release_check_has_the_render_check(self):
        text = (ROOT / 'tools/dev/release_check.py').read_text(encoding='utf-8')
        self.assertIn("sub.add_parser('render'", text)
        self.assertIn("'render'", text.split("if args.command == 'all':", 1)[1].split('return code', 1)[0])



class OverlaySets(unittest.TestCase):
    """run --set: more overlay settings for every run, after the plan's script (2 Dec: the opt-in field options)."""
    def test_sets_reach_the_overlay(self):
        from unittest import mock
        seen = {}
        def fake(repo, session, dll, out, players, minutes, sets):
            seen['sets'] = list(sets)
            return Path(out)
        with tempfile.TemporaryDirectory() as tmp:
            dll = Path(tmp) / 'x4lan_gate_64.dll'
            dll.write_bytes(b'gate')
            with mock.patch.object(rp.rc, 'session_overlay', fake), mock.patch.object(rp, 'no_hints', lambda out: None):
                rp.make_overlay(ROOT, Path(tmp) / 's', dll, 2, 1, IDS, '-t', ["native_gate_field_stores=true"])
        self.assertTrue(seen['sets'][0].startswith('native_gate_ui_replay_script='))
        self.assertEqual(seen['sets'][1:], ['native_gate_field_stores=true'])
        import argparse
        p = argparse.ArgumentParser()
        rp.add_run_args(p)
        args = p.parse_args(['--gate-dll', 'x', '--set', "native_gate_region_camera='sim'", '--set', 'native_gate_field_stores=true'])
        self.assertEqual(args.set, ["native_gate_region_camera='sim'", 'native_gate_field_stores=true'])

if __name__ == '__main__':
    unittest.main()
