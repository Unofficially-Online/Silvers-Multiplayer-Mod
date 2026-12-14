"""The desync record's runtime-ID rows (tools/dev/native_gate_probe.lua: ticklog.rid_ring_arm, ticklog.desync_rid_rows,
ticklog.rid_rows_after): with native_gate_desync_record (a default) and without native_gate_runtime_ids_rows, the gate's
runtime-ID row ring is armed but not written each step; at the first desync every PC writes the ring's rows of the steps
from DESYNC.parts before the first differing one (oldest first, behind a DESYNC_RID header), then the newer rows each step
until DESYNC.after. Three of the 9 Dec cross-PC splits parted in the rid part alone and no row named the allocation.

LuaJIT under lupa with a stand-in gate ring: this proves the Lua paths and the rows' order and window, not the gate's ring."""
from pathlib import Path
import re
import sys
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
PROBE = (ROOT / 'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
sys.path.insert(0, str(ROOT / 'tools/dev'))
import desync_explain  # noqa: E402


def chunk(name):
    """The text of `function ticklog.<name>(...)` up to its closing `end` at column 0."""
    m = re.search(r'^function ticklog\.%s\(.*?^end$' % re.escape(name), PROBE, re.S | re.M)
    assert m, name
    return m.group(0)


class DesyncRidRing(unittest.TestCase):
    def setUp(self):
        lua = self.lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute('''
          cfg = {native_gate_desync_record = true, native_gate_runtime_ids = 'set', native_gate_created_identities = true}
          written = {}
          ticklog = {DESYNC = {parts = 600, after = 120}, write = function(row) written[#written + 1] = row end}
          ring = {count = 0, first = 0, armed = 0}   -- the gate's ring: rows of ticks with shared allocations
          function add_row(tick, next_id, key)
            ring[ring.count] = string.format('index=%d tick=%d next=%016x count=1 first=0 last=0 threads=1/0/0 seq=0 sum=0 keys=%s',
              ring.count, tick, next_id, key)
            ring.count = ring.count + 1
          end
          gate = {
            runtime_ids_rows = function() ring.armed = ring.armed + 1 return 1 end,
            runtime_ids_row = function(i)
              if i >= ring.count then return nil end
              if i < ring.first then return 'index=' .. i .. ' evicted=1' end
              return ring[i]
            end,
          }
        ''')
        for name in ('ring_end', 'rid_ring_arm', 'desync_rid_rows', 'rid_rows_after'):
            lua.execute(chunk(name))

    def test_arm_needs_the_record_and_set_mode(self):
        lua = self.lua
        self.assertTrue(lua.eval('ticklog.rid_ring_arm()'))
        self.assertEqual(lua.eval('ring.armed'), 1)
        lua.execute("ticklog.rid_ring = nil; cfg.native_gate_runtime_ids = 'observe'")
        self.assertFalse(lua.eval('ticklog.rid_ring_arm()'))
        lua.execute("cfg.native_gate_runtime_ids = 'set'; cfg.native_gate_desync_record = nil")
        self.assertFalse(lua.eval('ticklog.rid_ring_arm()'))
        self.assertEqual(lua.eval('ring.armed'), 1)

    def test_record_window_order_and_after(self):
        lua = self.lua
        lua.execute('for t = 1, 2000 do if t % 3 ~= 0 then add_row(t, 0x10000 + t, string.format("%08x:1", t)) end end')
        lua.execute('ring.first = ring.count - 1024')   # the gate keeps 1,024 rows
        out = lua.eval('ticklog.desync_rid_rows(1900)')
        rows = [out[i] for i in range(1, len(out) + 1)]
        self.assertTrue(rows[0].startswith('DESYNC_RID first=1900 rows='))
        ticks = [int(re.search(r' tick=(\d+)', r).group(1)) for r in rows[1:]]
        self.assertEqual(ticks, sorted(ticks))
        self.assertEqual(ticks[0], 1300)                # 1900 - 600, the oldest kept
        self.assertEqual(ticks[-1], 2000)
        self.assertEqual(int(rows[0].split('rows=')[1].split()[0]), len(rows) - 1)
        self.assertTrue(all(r.startswith('RUNTIME_IDS_ROW index=') for r in rows[1:]))
        # desync_explain reads these rows
        self.assertTrue(desync_explain.RID_ROW.search(rows[1]))
        # newer rows each step until DESYNC.after
        lua.execute('ticklog.desync_after = 2010; ticklog.last = 2005; add_row(2003, 0x20000, "0000abcd:1")')
        lua.execute('ticklog.rid_rows_after()')
        self.assertEqual(lua.eval('#written'), 1)
        self.assertIn('tick=2003', lua.eval('written[1]'))
        lua.execute('ticklog.rid_rows_after()')
        self.assertEqual(lua.eval('#written'), 1)       # nothing new: nothing written
        lua.execute('ticklog.last = 2011; add_row(2011, 0x20001, "0000abce:1"); ticklog.rid_rows_after()')
        self.assertEqual(lua.eval('#written'), 1)       # past DESYNC.after

    def test_ring_shorter_than_the_window(self):
        lua = self.lua
        lua.execute('for t = 1, 50 do add_row(t, t, "00000001:1") end; ring.first = 10')
        out = lua.eval('ticklog.desync_rid_rows(40)')
        self.assertEqual(len(out), 1 + 40)              # rows 10..49 (ticks 11..50); the evicted ones end the walk
        self.assertEqual(lua.eval('ticklog.rid_cursor'), 50)

    def test_probe_wires_the_ring(self):
        self.assertIn("elseif ticklog and ticklog.rid_ring_arm() then log('RUNTIME_IDS_ROWS_ARMED ring') end", PROBE)
        self.assertIn('if ticklog.rid_ring and gate.runtime_ids_row then ticklog.emit(ticklog.desync_rid_rows(first)) end', PROBE)
        self.assertIn('elseif ticklog.rid_cursor then ticklog.rid_rows_after() end', PROBE)
        lua = LuaRuntime()
        why = lua.eval('function(s) local f, e = loadstring(s, "=native_gate_probe.lua") return e end')(PROBE)
        self.assertIsNone(why)


if __name__ == '__main__':
    unittest.main()
