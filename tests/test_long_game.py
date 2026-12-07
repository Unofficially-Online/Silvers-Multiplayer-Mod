"""Games without a time limit: what a hosted, continued or joined session's length is (the 40 minutes of the sessions made
by releases up to 0.26 count as none), and the relay's memory in a game of many hours. Synthetic: no X4."""
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'src'), str(ROOT / 'tools'), str(ROOT / 'tools/dev'), str(ROOT / 'tests')]
import build_play_overlay                                                     # noqa: E402
import native_gate_adaptive as adaptive                                       # noqa: E402
import native_gate_join                                                       # noqa: E402
import native_gate_relay as relay                                             # noqa: E402
import netplay_fakes as fakes                                                 # noqa: E402
from lockstep.launcher import netkit, resume, session                         # noqa: E402
from lockstep.master import relays                                            # noqa: E402
spec = importlib.util.spec_from_file_location('adaptive_tests_for_long_games', ROOT / 'tests/test_native_gate_adaptive.py')
adaptive_tests = importlib.util.module_from_spec(spec)
spec.loader.exec_module(adaptive_tests)
TOKEN = 'a' * 32
LIMIT = session.NO_LIMIT_MINUTES


def recipe(minutes):
    return dict(fakes.recipe_for(2, 'a' * 64, 'b' * 64), minutes=minutes)


class Length(unittest.TestCase):
    def test_no_limit_is_the_gates_bound_at_every_rate(self):
        end = build_play_overlay.window_end(LIMIT)
        self.assertLess(end + session.PLAY_TAIL_TICKS, build_play_overlay.TICK_MAX)
        self.assertGreater(end, build_play_overlay.TICK_MAX - 1000)
        self.assertGreater(end / 60 / 3600, 38)      # hours at 60 Hz, the fastest
        with self.assertRaises(SystemExit):
            build_play_overlay.window_end(LIMIT + 1)
        netkit.validate_recipe(recipe(LIMIT))        # what a joiner takes from a host
        with self.assertRaisesRegex(netkit.KitError, 'refused: minutes'):
            netkit.validate_recipe(recipe(LIMIT + 1))
        with self.assertRaisesRegex(netkit.KitError, 'refused: save_every'):
            netkit.validate_recipe(dict(recipe(LIMIT), save_every=601))

    def test_only_the_old_default_counts_as_no_limit(self):
        self.assertEqual([session.game_minutes(m) for m in (40, 40.0, 3, 20, 41, 360, LIMIT)], [LIMIT, LIMIT, 3, 20, 41, 360, LIMIT])
        self.assertEqual([session.length_text({'minutes': m}) for m in (40, 40.0, LIMIT, 20, 360.0)], ['', '', '', ', 20 minutes', ', 360 minutes'])
        self.assertEqual(session.length_text({}), '')

    def test_a_hosted_session_is_made_without_a_limit(self):
        kit = mock.Mock(gate_dll=Path('gate.dll'))
        command = netkit.new_session_command(kit, 2, 'coop', 'x4ep1_gamestart_discover', Path('out'))
        self.assertEqual(command[command.index('--minutes') + 1], str(LIMIT))

    def test_a_continued_game_drops_the_old_limit_and_keeps_another(self):
        for own, given, want in ((40, None, LIMIT), (40.0, None, LIMIT), (20, None, 20), (40, 40, 40), (40, 5.0, 5.0)):
            cmd = resume.overlay_command(recipe(own), 'save', 'session.json', 'dll', 'out', given)
            self.assertEqual(float(cmd[cmd.index('--minutes') + 1]), want, (own, given))

    def test_the_masters_relay_takes_the_length(self):
        data = dict(recipe(LIMIT), window=[40, build_play_overlay.window_end(LIMIT)])
        settings = relays.recipe_settings(json.dumps(data).encode(), 2, (), adaptive=True)
        self.assertEqual((settings.ticks, settings.adaptive), (data['window'][1] + 1, True))

    def host(self, minutes, code=0):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        overlay, save = folder / 'overlay', folder / 'session-save.xml.gz'
        overlay.mkdir()
        save.write_bytes(b'save')
        (overlay / netkit.RECIPE).write_text(json.dumps(recipe(minutes)))
        runs, log = [], []

        def run(command, **kw):
            runs.append(command)
            if not code:
                out = Path(command[command.index('--out') + 1])
                out.mkdir()
                (out / netkit.RECIPE).write_text(json.dumps(recipe(float(command[command.index('--minutes') + 1]))))
            return mock.Mock(returncode=code, stdout='', stderr='')
        files = netkit.session_of_overlay(overlay, save)
        return files, netkit.session_unlimited(mock.Mock(gate_dll=folder / 'gate.dll'), files, log.append, run), runs, log

    def test_an_old_kept_session_is_hosted_without_its_limit(self):
        files, again, runs, _ = self.host(40.0)
        self.assertEqual((len(runs), again.recipe['minutes'], again.overlay), (1, LIMIT, files.overlay))
        self.assertEqual(json.loads((files.overlay / netkit.RECIPE).read_text())['minutes'], LIMIT)
        self.assertEqual(sorted(p.name for p in files.overlay.parent.glob('overlay*')), ['overlay'])

    def test_a_session_of_another_length_is_hosted_as_it_is(self):
        for minutes in (3, 20, LIMIT):
            files, again, runs, _ = self.host(minutes)
            self.assertIs(again, files)
            self.assertFalse(runs)

    def test_a_session_that_cannot_be_built_again_is_still_hosted(self):
        files, again, runs, log = self.host(40, code=1)
        self.assertIs(again, files)
        self.assertEqual(len(runs), 1)
        self.assertTrue((files.overlay / netkit.RECIPE).is_file())
        self.assertIn('keeps its 40-minute limit', log[-1])


class RelayMemory(unittest.TestCase):
    """The relay of a journaled play session forgets the ticks HISTORY_TICKS back (Barrier.prune)."""
    KEEP, TICKS = 400, 1500      # (more than SETTLED_MARGIN: a light checkpoint counts a tick before it is forgotten)

    def setUp(self):
        self.enterContext(mock.patch.object(relay, 'HISTORY_TICKS', self.KEEP))

    def report(self, slot, tick, version, digest='b'):
        game = struct.pack('>d', 20 + tick / 30).hex()
        tail = {4: ['2', '1', '4d01'], 5: ['2', '1' if tick else '0', '4d01' if tick > 60 else '']}[version]
        return '|'.join(['NGSTATE', str(version), TOKEN, str(slot), str(tick), game, game, digest * 64, *tail]).encode()

    def play(self, b, version, split=None):
        start = b.released + 1
        for tick in range(start, self.TICKS):
            for slot in (1, 2):
                digest = 'c' if split and split <= tick < split + 3 and slot == 2 else 'b'
                b.receive(self.report(slot, tick, version, digest), ('127.0.0.1', 10000 + slot), tick / 30)
            self.assertEqual((b.released, b.failed), (tick, None))
            b.light = b.summary(light=True)
            b.prune(b.released - 1)
        return b

    def barriers(self):
        common = dict(ticks=10**6, hold_tick=10**6, relative_real=True, tick_hz=30, observe=True, clients=2)
        yield relay.Barrier(TOKEN, lookahead=1, **common), 4
        yield relay.DropBarrier(TOKEN, lookahead=1, stall_drop_ms=15000, **common), 4
        yield native_gate_join.JoinBarrier(TOKEN, lookahead=1, **common), 4
        b, _, _ = adaptive_tests.measured_barrier(**common)
        yield b, 5

    def test_a_long_game_keeps_the_last_ticks_and_says_the_same(self):
        for b, version in self.barriers():
            name = type(b).__name__
            self.play(b, version, split=100)
            for table in (b.states, b.arrivals, b.slot_arrivals, b.released_at, getattr(b, 'meta', {}), getattr(b, 'released_by', {})):
                self.assertLess(len(table), self.KEEP + 20, name)
            self.assertTrue({0, 97, 100, 103, self.TICKS - 1} <= set(b.states), name)     # the clock's origin, the desync
            self.assertEqual((b.mismatches, b.kept_from), ([100, 101, 102], self.TICKS - self.KEEP), name)
            full = b.summary()
            self.assertEqual((full['common_tick_count'], full['history_from']), (self.TICKS, b.kept_from), name)
            self.assertEqual(b.light['common_tick_count'], self.TICKS, name)
            json.dumps(full)

    def test_a_report_of_a_forgotten_tick_is_not_answered(self):
        for b, version in self.barriers():
            self.play(b, version)
            states = len(b.states)
            for tick in (0, 1, 5, b.kept_from - 1):
                self.assertEqual(b.receive(self.report(1, tick, version), ('127.0.0.1', 10001), 99.0), [], tick)
            self.assertEqual((len(b.states), b.failed), (states, None))
            out = b.receive(self.report(1, b.released, version), ('127.0.0.1', 10001), 99.0)   # a lost permit's resend
            self.assertTrue(any(p.startswith(b'NGGO|') for _, p in out), type(b).__name__)

    def test_a_joiner_gets_no_permit_of_a_forgotten_tick(self):
        b = native_gate_join.JoinBarrier(TOKEN, lookahead=1, ticks=10**6, hold_tick=10**6, relative_real=True, tick_hz=30, observe=True)
        self.play(b, 4)
        self.assertIsNone(b.replay_permit(2, b.kept_from + 1))
        self.assertIsNotNone(b.replay_permit(2, b.kept_from + 2))

    def test_nothing_is_forgotten_before_the_journal_has_it(self):
        b = relay.Barrier(TOKEN, lookahead=1, ticks=10**6, hold_tick=10**6, relative_real=True, tick_hz=30)
        b.released = 5000
        b.prune(10)
        self.assertEqual(b.kept_from, 11)


if __name__ == '__main__':
    unittest.main()
