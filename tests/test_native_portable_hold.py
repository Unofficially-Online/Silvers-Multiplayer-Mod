"""Source boundaries complement the actual-memory/UDP mutation harness."""
from pathlib import Path
import unittest
from native_text import code  # noqa: E402

ROOT = Path(__file__).resolve().parents[1] / 'src/native/engine'


class PortableLocalHold(unittest.TestCase):
    def test_physical_guards_stay_outside_canonical_schema(self):
        canonical = code((ROOT / 'core/net/portable_state.h').read_text())
        wire = code((ROOT / 'core/net/portable_wire.h').read_text())
        for field in ('unpaused', 'portable_native_hold', 'world_bank_phase'):
            self.assertNotIn(code(field), canonical)
            self.assertNotIn(code(field), wire)
        source = code((ROOT / 'core/net/portable_windows.h').read_text())
        self.assertIn(code('portable_native_holds[tick]=held;'), code(source))
        self.assertEqual(source.count(code('portable_native_holds[tick]=')), 1)

    def test_full_reread_and_final_guard_remain_before_acceptance(self):
        source = code((ROOT / 'core/net/portable_transport.h').read_text())
        held = source[source.index(code('static int portable_transport_held(')):source.index(code('static int portable_transport_accept('))]
        self.assertIn(code('portable_native_two_pass('), held)
        self.assertIn(code('portable_native_hold_same(&held,&portable_native_holds[tick])'), code(held))
        accept = source[source.index(code('static int portable_transport_accept(')):source.index(code('static void portable_transport_terminal('))]
        sample = accept.index(code('int held=portable_transport_held(tick,frame,loading);'))
        lock = accept.index(code('AcquireSRWLockExclusive'), sample)
        guard = accept.index(code('portable_native_hold_current(&portable_native_holds[tick],frame,loading)'), lock)
        self.assertLess(guard, accept.index(code('++stats.issued')))
        self.assertLess(guard, accept.index(code('portable_wire_draining=1')))
        self.assertLess(accept.index(code('ReleaseSRWLockExclusive')), sample)

    def test_reader_writer_pins_only_reconstruct_owned_dt_word(self):
        source = code((ROOT / 'core/net/portable_windows.h').read_text())
        pins = source[source.index(code('static int portable_native_clock_pins(')):source.index(code('static int portable_native_hold_read('))]
        self.assertIn(code('hash_ok(X4P(0x4b5e50),57,'), code(pins))
        self.assertIn(code('unsigned char tick[2127]'), pins)
        self.assertLess(pins.index(code('observed!=0x9066')), pins.index(code('memcpy(tick+0xfa3302-TICK_RVA,&original,2)')))
        self.assertEqual(pins.count(code('portable_native_clock_owned()')), 2)
        self.assertNotIn(code('VirtualProtect'), source)

    def test_held_samples_repeat_existing_boundary_guards(self):
        source = code((ROOT / 'core/net/portable_windows.h').read_text())
        read = source[source.index(code('static int portable_native_hold_read(')):source.index(code('static int portable_native_hold_same('))]
        for guard in ('caller_frame && !loading', 'portable_native_clock_owned()', 'world_identity_installed',
                      'imported==world_identity_patched_word', 'X4P(TABLE_RVA)', 'hold->table+0x130',
                      '!hold->loading', 'X4P(SPEED_RVA)', '0x3ff0000000000000'):
            self.assertIn(code(guard), code(read))
        same = source[source.index(code('static int portable_native_hold_same(')):source.index(code('static int portable_native_hold_current('))]
        for guard in ('a->frame==b->frame', 'a->table==b->table', 'a->loading==b->loading', 'a->speed==b->speed'):
            self.assertIn(code(guard), code(same))
        transport = code((ROOT / 'core/net/portable_transport.h').read_text())
        fail = transport[transport.index(code('static void portable_transport_fail(')):transport.index(code('static int portable_transport_send('))]
        self.assertLess(fail.index(code('AcquireSRWLockExclusive')), fail.index(code('stats.active && !portable_wire_finish_started')))
        self.assertLess(fail.index(code('ReleaseSRWLockExclusive')), fail.index(code('finish(76)')))


if __name__ == '__main__':
    unittest.main()
