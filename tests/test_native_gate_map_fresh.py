"""tools/dev/native_gate_map_fresh_core.lua (LuaJIT via lupa): the places every player's map shows travel as changes in the
'mapview' input section, and every client refreshes the same places at the same tick. No X4."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime, LuaError

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(DEV))
import native_gate_defaults as defaults  # noqa: E402
import native_gate_inputs as inputs_ref  # noqa: E402

CORE = (DEV / 'native_gate_map_fresh_core.lua').read_text(encoding='utf-8')
MUX = (DEV / 'native_gate_inputs_core.lua').read_text(encoding='utf-8')


def ref(n):
    return f'{n:010x}'


class Client:
    """One synthetic client: its own map (wants) and what it refreshed, tick by tick."""

    def __init__(self, slot, observe=False):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(CORE)
        self.slot, self.wants, self.refreshed, self.gone, self.lines = slot, [], [], set(), []
        make = self.lua.eval('function(slot,observe,wants,refresh,log) return X4LAN_MAP_FRESH_CORE.client{slot=slot,'
                             'observe=observe,wants=wants,refresh=refresh,log=log} end')
        self.c = make(slot, observe, lambda: ','.join(self.wants), self.refresh, self.lines.append)

    def refresh(self, place):
        if place in self.gone:
            return 0
        self.refreshed.append(place)
        return 1

    def apply(self, tick, blobs):
        self.refreshed.clear()
        return self.c.apply(tick, self.lua.table_from(blobs))

    def sets(self):
        return [list(self.c.sets[k].list.values()) for k in range(1, 9)]


class Session:
    """N clients, each blob applied `delay` ticks after it was proposed."""

    def __init__(self, n, delay=5, start=1):
        self.clients = [Client(k) for k in range(1, n + 1)]
        self.tick, self.delay, self.queue = start, delay, [[''] * n for _ in range(delay)]

    def step(self, ticks=1):
        for _ in range(ticks):
            blobs = self.queue.pop(0)
            receipts = {c.apply(self.tick, blobs) for c in self.clients}
            assert len(receipts) == 1, receipts
            assert len({tuple(c.refreshed) for c in self.clients}) == 1
            self.queue.append([c.c.proposal(self.tick, 400) or '' for c in self.clients])
            self.last = blobs
            self.tick += 1
        return receipts.pop()


class CodecTests(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(CORE)
        self.K = self.lua.globals().X4LAN_MAP_FRESH_CORE

    def encode(self, *ops):
        return self.K.encode(self.lua.table_from([self.lua.table_from({'add': a, 'ref': r}) for a, r in ops]))

    def test_changes_round_trip_and_fit_the_container(self):
        ops = [(True, ref(0x7b)), (False, ref(0x912)), (True, 'ffffffffff'), (True, ref(1))]
        self.assertEqual(self.encode(*ops[:2]), '01' + '017b00000000' + '001209000000')
        for n in range(1, 5):
            text = self.encode(*ops[:n])
            self.assertEqual([(o.add, o.ref) for o in self.K.decode(text).values()], ops[:n])
            self.assertEqual(inputs_ref.decode(inputs_ref.encode({'mapview': text})), {'mapview': text})

    def test_malformed_changes_are_refused(self):
        for text in ('', '01', '02017b00000000', '01027b00000000', '01010000000000', '01017b000000', '01' + '017b00000000' * 5, '01017B00000000'):
            self.assertIsInstance(self.K.decode(text), tuple, text)
            self.assertIsNone(self.K.decode(text)[0], text)
        for bad in ([], [(True, '7b')], [(True, ref(0))], [(True, 'x' * 10)], [(True, ref(1))] * 5):
            self.assertIsNone(self.encode(*bad)[0], bad)


class SessionTests(unittest.TestCase):
    def test_one_map_is_refreshed_on_every_client_and_ends(self):
        for slot in range(1, 9):
            with self.subTest(slot=slot):
                s = Session(8)
                viewer = s.clients[slot - 1]
                viewer.wants = [ref(0x58), ref(0x59)]
                s.step(5)
                self.assertTrue(all(not c.refreshed for c in s.clients))
                s.step(4)
                for c in s.clients:
                    self.assertEqual(c.sets()[slot - 1], [ref(0x58), ref(0x59)])
                ticks = []
                for _ in range(4):
                    s.step()
                    ticks.append(list(s.clients[0].refreshed))
                self.assertEqual(ticks.count([ref(0x58), ref(0x59)]), 2)   # every second tick
                self.assertEqual(ticks.count([]), 2)
                s.step(10)
                self.assertTrue(all(b == '' for b in s.last))              # an unchanged list costs nothing
                viewer.wants = [ref(0x59)]
                s.step(12)
                self.assertTrue(all(c.sets()[slot - 1] == [ref(0x59)] for c in s.clients))
                viewer.wants = []
                s.step(12)
                self.assertTrue(all(c.sets() == [[]] * 8 and not c.refreshed for c in s.clients))

    def test_two_maps_on_one_sector_refresh_it_once(self):
        s = Session(2)
        s.clients[0].wants = s.clients[1].wants = [ref(0x60)]
        s.step(12)
        while s.step() is None:
            pass
        self.assertEqual(s.clients[0].refreshed, [ref(0x60)])
        s.clients[0].wants = []
        s.step(13)
        while s.step() is None:
            pass
        self.assertEqual(s.clients[1].refreshed, [ref(0x60)])             # the other player still looks at it

    def test_the_caps(self):
        s = Session(8, delay=3)
        for k, c in enumerate(s.clients):
            c.wants = [ref(0x1000 * (k + 1) + i) for i in range(40)]
        s.step(60)
        c = s.clients[0]
        self.assertEqual([len(x) for x in c.sets()], [16] * 8)
        seen, turns = set(), 0
        for _ in range(6):
            s.step()
            if c.refreshed:
                self.assertEqual(len(c.refreshed), 48)
                self.assertEqual(len(set(c.refreshed)), 48)
                seen.update(c.refreshed)
                turns += 1
        self.assertEqual((turns, len(seen)), (3, 128))                    # 128 places: all of them in three turns
        self.assertTrue(all(len(b) <= 50 for b in s.last))

    def test_a_dropped_blob_is_sent_again(self):
        c = Client(2)
        c.wants = [ref(5)]
        self.assertIsNotNone(c.c.proposal(10, 400))
        self.assertIsNone(c.c.proposal(11, 400))
        self.assertIsNone(c.c.proposal(99, 400))
        self.assertIsNotNone(c.c.proposal(100, 400))
        c.c.refused(100, 'overflow')
        self.assertIsNotNone(c.c.proposal(101, 400))
        self.assertIsNone(Client(1).c.proposal(1, 400))

    def test_the_budget(self):
        c = Client(1)
        c.wants = [ref(i) for i in range(1, 9)]
        self.assertIsNone(c.c.proposal(1, 13))
        self.assertEqual(len(c.c.proposal(2, 14)), 14)
        self.assertEqual(len(c.c.proposal(3, 400)), 50)

    def test_a_missing_place_and_a_bad_payload_end_nothing(self):
        c = Client(1)
        c.gone.add(ref(7))
        receipt = c.apply(2, ['01' + '010700000000' + '010800000000', '01ff', ''])
        self.assertEqual(c.refreshed, [ref(8)])
        self.assertEqual(receipt, f'MAPVIEW_1|1:a{ref(7)}+,1:a{ref(8)}+,2:refused_length,r2/1')

    def test_observe_sends_the_lists_and_refreshes_nothing(self):
        c = Client(1, observe=True)
        self.assertEqual(c.apply(2, ['01' + '010800000000']), f'MAPVIEW_1|1:a{ref(8)}+,r1/0')
        self.assertEqual(c.refreshed, [])


class JoinTests(unittest.TestCase):
    def test_a_joiner_takes_the_lists_and_goes_on_alike(self):
        s = Session(2, start=100)
        s.clients[0].wants, s.clients[1].wants = [ref(0x11)], [ref(0x22), ref(0x33)]
        s.step(20)
        T = s.tick + 24
        for c in s.clients:
            c.c.hold(T)
        while s.tick <= T:
            s.step()
            self.assertEqual(s.clients[0].refreshed, [])                  # nothing half published in the save
        joiner = Client(3)
        joiner.c.restore(s.clients[0].c.state())
        self.assertEqual(joiner.c.state(), s.clients[1].c.state())
        s.clients.append(joiner)
        for row in s.queue:
            row.append('')
        s.step(10)
        self.assertEqual(joiner.refreshed, [])
        joiner.wants = [ref(0x44)]
        s.step(20)
        while s.step() is None:
            pass
        self.assertEqual(joiner.refreshed, [ref(0x11), ref(0x22), ref(0x33), ref(0x44)])
        for c in s.clients:                                               # player 2 leaves: an ABORT at one tick
            c.c.clear(2)
        s.clients[1].wants = []
        s.step(2)
        self.assertEqual(s.clients[0].c.sets[2].list[1], None)

    def test_the_state_text(self):
        c = Client(1)
        self.assertEqual(c.c.state(), 'v1|0|-')
        c.c.restore(f'v1|500|2:{ref(1)}+{ref(2)};8:{ref(3)}')
        self.assertEqual(c.c.state(), f'v1|500|2:{ref(1)}+{ref(2)};8:{ref(3)}')
        for bad in ('', 'v2|0|-', 'v1|0|', f'v1|0|9:{ref(1)}', f'v1|0|1:{ref(1)}+{ref(1)}', 'v1|0|1:zz'):
            with self.assertRaises(LuaError):
                c.c.restore(bad)


class WiringTests(unittest.TestCase):
    def test_the_section_rides_the_multiplexer(self):
        c = Client(2)
        c.lua.execute(MUX)
        c.lua.globals().adapter = c.c
        c.lua.execute("M=X4LAN_INPUT_MUX_CORE.mux();M.register('mapview','map_fresh',adapter)")
        c.wants = [ref(9)]
        blob = c.lua.eval('M.proposal(1)')
        self.assertEqual(inputs_ref.decode(blob), {'mapview': '01010900000000'})
        receipt = c.lua.eval(f"M.apply(2,{{'','{blob}'}},2,2)")
        self.assertEqual(receipt, f'INPUTS_1|2|1:-,2:mapview|mapview:1/7|MAPVIEW_1|2:a{ref(9)}+,r1/1')

    def test_it_ships_and_is_on_by_default(self):
        self.assertIn('ui/native_gate_map_fresh_core.lua', defaults.UI_FILES)
        text = (DEV / 'native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_map_fresh',true,", text)
        self.assertLess(text.index("{'native_gate_map_specs'"), text.index("{'native_gate_map_fresh'"))


if __name__ == '__main__':
    unittest.main()
