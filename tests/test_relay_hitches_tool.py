"""tools/dev/relay_hitches.py: a relay's input journal (or full report) with its relay.log and the slots' X4 logs, read
into HITCH rows that name the cause (a save, the relay's own write, a slow slot) and PACE rows. Made-up files only."""
import gzip
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('relay_hitches', ROOT/'tools/dev/relay_hitches.py')
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
STEP = 1/30


def game(ticks=4000, save_at=1800, relay_every=60.0, slow_slot_from=None):
    """(tick, released_at, arrived) of a 3-slot game: a 3.3 s save on every PC at save_at, the old relay's write every
    relay_every s (every report read together 1.5 s later), slot 3 at 50 ms a step from slow_slot_from."""
    rows, t, next_write = [], 1000.0, 1000.0 + relay_every
    for tick in range(ticks):
        step = 0.05 if slow_slot_from is not None and tick >= slow_slot_from else STEP
        if tick == save_at:
            t += 3.3
            arrived = {1: t, 2: t-0.21, 3: t-0.3}
        elif t + step >= next_write:
            next_write += relay_every
            t += 1.5
            arrived = {1: t-0.0004, 2: t-0.0002, 3: t}
        else:
            t += step
            arrived = {1: t-0.02, 2: t-0.015, 3: t} if step > STEP else {1: t-0.003, 2: t-0.002, 3: t-0.001}
        rows.append((tick, t, arrived))
    return rows


def write_journal(folder, rows, gz=True):
    path = Path(folder)/('native-inputs.jsonl.gz' if gz else 'native-inputs.jsonl')
    lines = ''.join(json.dumps({'tick': tick, 'released_at': at, 'rows': {}, 'arrived': {str(s): v for s, v in arrived.items()}})
                    + '\n' for tick, at, arrived in rows) + '{"tick": 40'          # a relay killed mid-line
    if gz:
        with gzip.open(path, 'wt', encoding='utf-8') as out:
            out.write(lines)
    else:
        path.write_text(lines, encoding='utf-8')
    return path


class RelayHitchesTool(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.out = []

    def tearDown(self):
        self.tmp.cleanup()

    def test_a_journal_with_logs_names_each_cause(self):
        write_journal(self.dir, game())
        (self.dir/'relay.log').write_text('NATIVE_GATE RELAY READY\nNATIVE_GATE STALL slot=3 tick=2500 waited_ms=1100\n')
        log = self.dir/'s3.log'
        log.write_text('[=ERROR=] 1.00 [X4LAN] NATIVE_GATE PERIODIC_SAVE saved tick=1800 file=mpsave/s1800.xml.gz '
                       'bytes=1 sha256=00 ms=2990 at=1801\n'
                       '[X4LAN] NATIVE_GATE RENDER_MIDSTEP tick=1740 armed=1 busy_us=31000 busy_mean_us=30000 x=1\n')
        self.assertEqual(tool.main([str(self.dir), '--log', f'3={log}', '--anchor', '0=21:00:00'], out=self.out.append), 0)
        hitches = [line for line in self.out if line.startswith('HITCH')]
        save = next(line for line in hitches if 'tick=1800 ' in line)
        self.assertIn('kind=every held_by=1,2,3 ', save)
        self.assertIn('s3 PERIODIC_SAVE 2990 ms', save)
        relay_rows = [line for line in hitches if 'kind=relay' in line]
        self.assertGreaterEqual(len(relay_rows), 2)
        self.assertTrue(all('the late reports were read together' in line for line in relay_rows))
        self.assertTrue(self.out[0].startswith('native-inputs.jsonl.gz: 4000 released ticks'))
        self.assertTrue(any(line.startswith('PACE  21:0') for line in self.out))
        self.assertTrue(save.startswith('HITCH 21:0'))

    def test_a_slow_slot_shows_in_pace(self):
        rows = game(ticks=3000, save_at=-1, relay_every=1e9, slow_slot_from=1000)
        write_journal(self.dir, rows, gz=False)
        tool.main([str(self.dir/'native-inputs.jsonl'), '--pace-s', '20', '--json'], out=self.out.append)
        result = json.loads(self.out[0])
        paces = [r for r in result['records'] if r['what'] == 'pace']
        late = paces[-1]
        self.assertLess(late['steps_per_s'], 21)
        self.assertEqual(sorted(late['held_ms']), ['3'])
        self.assertFalse([r for r in result['records'] if r['what'] == 'hitch'])

    def test_the_old_relays_minute_write_with_one_slot_left(self):
        """A one-slot hitch in step with the old relay's minute writes is that write (3 Dec 21:24:35, 21:26:35)."""
        rows = game(ticks=6000, save_at=-1)
        index = next(i for i, (tick, at, arrived) in enumerate(rows) if at - rows[0][1] > 150 and
                     abs(arrived[1] - arrived[3]) < 0.001 and arrived[1] - rows[i-1][1] > 1)
        tick, at, _ = rows[index]
        before = rows[index-1][1]
        rows[index] = (tick, at, {1: before-0.003, 2: before-0.02, 3: at})          # only slot 3's report left
        write_journal(self.dir, rows)
        tool.main([str(self.dir)], out=self.out.append)
        row = next(line for line in self.out if f'tick={tick} ' in line)
        self.assertIn('kind=relay held_by=3 ', row)
        self.assertIn("at the old relay's 60 s report write", row)

    def test_a_light_checkpoint_needs_the_journal(self):
        (self.dir/'native-barrier.json').write_text(json.dumps({'checkpoint': {'light': True}, 'states': {}}))
        with self.assertRaises(SystemExit):
            tool.main([str(self.dir/'native-barrier.json')], out=self.out.append)

    def test_release_times_fall_back_to_the_journal(self):
        """perf_stats and census_perf: a run whose relay was killed before its end has a light checkpoint only."""
        rows = game(ticks=50, save_at=-1)
        write_journal(self.dir, rows, gz=False)
        (self.dir/'native-barrier.json').write_text(json.dumps({'checkpoint': {'light': True}, 'states': {}}))
        self.assertEqual(tool.release_times(self.dir), {tick: at for tick, at, _ in rows})
        (self.dir/'native-barrier.json').write_text(json.dumps({'released_at': {'0': 1.5, '1': 1.6}}))
        self.assertEqual(tool.release_times(self.dir), {0: 1.5, 1: 1.6})
        self.assertEqual(tool.release_times(self.dir/'nothing'), {})

    def test_a_full_report(self):
        rows = game(ticks=2000)
        (self.dir/'native-barrier.json').write_text(json.dumps({
            'tick_hz': 30, 'released_at': {str(t): at for t, at, _ in rows},
            'arrived': {str(t): {str(s): v for s, v in arrived.items()} for t, _, arrived in rows}}))
        tool.main([str(self.dir)], out=self.out.append)
        self.assertTrue(any('tick=1800 ' in line and 'kind=every' in line for line in self.out))


if __name__ == '__main__':
    unittest.main()
