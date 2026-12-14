"""tools/dev/journal_replay.py prepare: the recorded plan, the journal's shape, the overlay copy with its manifest (no game)."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
sys.path.insert(0, str(ROOT / 'src'))
import journal_replay  # noqa: E402
from lockstep.launcher import extension  # noqa: E402


class PrepareTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.run, self.session = root / 'run', root / 'session'
        (self.run).mkdir()
        (self.run / 'relay.log').write_text('NATIVE_GATE RELAY READY\nNATIVE_GATE PLAN epoch=1 k=6 lag=7 pilot_delay=9 rtt_p90_ms=185\n')
        rows = [{'tick': t, 'rows': {'1': {'blob': '', 'digest': 'a' * 64}, '2': {'blob': '', 'digest': 'a' * 64}}} for t in range(5)]
        (self.run / 'native-inputs.jsonl').write_text(''.join(json.dumps(r) + '\n' for r in rows), encoding='ascii')
        overlay = self.session / 'overlay'
        for name, text in (('ui/config.lua.append', 'X4LAN_CONFIG.port = @X4LANE_PORT@\n'), ('ui.xml.files', 'ui/x.lua\n'),
                           ('native/x4lan_gate_64.dll', 'kit gate')):
            (overlay / name).parent.mkdir(parents=True, exist_ok=True)
            (overlay / name).write_text(text)
        journal_replay.write_manifest(overlay)
        (self.session / 'session-save.xml.gz').write_bytes(b'save')
        self.dll = root / 'gate.dll'
        self.dll.write_text('replay gate')

    def tearDown(self):
        self.tmp.cleanup()

    def test_prepare_copies_swaps_and_signs(self):
        out = Path(self.tmp.name) / 'out'
        info = journal_replay.prepare(self.run, self.session, out, self.dll, ['X4LAN_CONFIG.native_gate_trace_window = {1,2}'])
        self.assertEqual((info['plan'], info['players'], info['last_tick']), ('6:9', 2, 4))
        self.assertEqual((out / 'overlay/native/x4lan_gate_64.dll').read_text(), 'replay gate')
        self.assertTrue((out / 'overlay/ui/config.lua.append').read_text().endswith('native_gate_trace_window = {1,2}\n'))
        self.assertEqual(len(extension.verify_overlay(out / 'overlay')), 3)
        self.assertEqual((self.session / 'overlay/native/x4lan_gate_64.dll').read_text(), 'kit gate')   # the original stays
        line = journal_replay.play_line(out, info, 3)
        self.assertIn('--replay-plan 6:9', line)
        self.assertIn('--ticks 3', line)
        self.assertTrue(line.startswith('X4LAN_REPLAY_INPUTS=1 '))
        with self.assertRaises(SystemExit):
            journal_replay.prepare(self.run, self.session, out)   # never into an existing folder

    def test_a_newer_ui_file_goes_over_the_overlays_before_the_manifest(self):
        newer = Path(self.tmp.name) / 'config.lua.append'
        newer.write_text('X4LAN_CONFIG.port = 1' + chr(10))
        out = Path(self.tmp.name) / 'out_ui'
        info = journal_replay.prepare(self.run, self.session, out, None, ['X4LAN_CONFIG.native_gate_ctl_flip_script = {{1,220,1}}'], [newer])
        self.assertTrue((out / 'overlay/ui/config.lua.append').read_text().startswith('X4LAN_CONFIG.port = 1' + chr(10)))
        self.assertEqual(len(extension.verify_overlay(out / 'overlay')), 3)
        self.assertEqual(info['ui'], [str(newer)])
        stray = Path(self.tmp.name) / 'nothing_like_it.lua'
        stray.write_text('')
        with self.assertRaises(SystemExit):
            journal_replay.prepare(self.run, self.session, Path(self.tmp.name) / 'out_stray', None, (), [stray])

    def test_absent_slots_start_no_client(self):
        from lockstep.launcher import session
        self.assertEqual(session.replay_absent(['--replay-journal', 'j', '--replay-absent', '2']), {2})
        self.assertEqual(session.replay_absent(['--replay-absent=1,3']), {1, 3})
        self.assertEqual(session.replay_absent(['--replay-plan', '6:9']), set())

    def test_a_game_without_a_plan_is_refused(self):
        (self.run / 'relay.log').write_text('NATIVE_GATE RELAY READY\n')
        with self.assertRaises(SystemExit):
            journal_replay.prepare(self.run, self.session, Path(self.tmp.name) / 'out2')


if __name__ == '__main__':
    unittest.main()
