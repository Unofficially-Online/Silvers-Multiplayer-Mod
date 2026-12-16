"""The probe's hex IDs past 32 bits (LuaJIT via lupa, no X4).

LuaJIT's tonumber(text, 16) parses through the C library's unsigned long, which is 32 bits on Windows: every value
above 0xffffffff comes back as 0xffffffff there (lupa's LuaJIT and X4's own lua51_64.dll both do it). The map refresh
(native_gate_map_fresh, on in every session) carries each place as ten hex digits through the input, so a place above
32 bits reached the gate as 4294967295 on Windows. The probe reads such IDs with hex_number, in 32-bit halves."""
from pathlib import Path
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / 'tools/dev/native_gate_probe.lua').read_text()
MUX = (ROOT / 'tools/dev/native_gate_inputs_core.lua').read_text()
MAP_FRESH_CORE = (ROOT / 'tools/dev/native_gate_map_fresh_core.lua').read_text()

# Places as the gate writes them (presentation/ui/map_fresh.h: %010llx) and the IDs the gate must receive.
PLACES = {
    'e0e0000104': 0xe0e0000104,     # 40 bits, the shape of a real runtime ID
    '0100000000': 0x100000000,      # the first value past 32 bits
    'ffffffffff': 0xffffffffff,     # the largest ten-digit place
    '00ffffffff': 0xffffffff,       # the largest value tonumber(text, 16) still reads right
    '000000007b': 0x7b,
}


class MapFreshHexTests(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute('''
          X4LAN_CONFIG={native_gate_defaults=false,native_gate_test=true,test_profile='45841',slot='p1',
            native_gate_clients=2,native_gate_map_fresh=true,native_gate_map_specs=true,
            native_gate_hash='clock',native_gate_snapshot_sha=string.rep('a',64),
            port=12345,token=string.rep('c',32)}
          X4LAN_SHA256={digest=function() return string.rep('b',64) end}
          added={}
          asked_rows={}
          state={active=1,boot_phase=0,issued=0,report_tick=0,rng='0',wire_version=3,clients=2,inputs={'',''}}
          local gate={boot=function() return 0 end,
            poll=function() return state end,
            load_requested=function() return 1 end,
            report=function() return 1 end,
            stop=function() return 1 end,
            wire=function() return 1 end,
            propose=function() return 1 end}
          gate.map_fresh_wants=function() return nil end
          gate.map_fresh_add=function(id) added[#added+1]=id;return 1 end
          gate.map_fresh_row=function(id) asked_rows[#asked_rows+1]=id;return nil end
          gate.map_fresh_status=function() return 'map fresh' end
          package.loadlib=function() return function() return gate end end
          local ffi={cdef=function() end,typeof=function() return true end,string=function(s) return s end,
            C={GetSaveFolderPath=function() return 'fake/45841/save' end,
              GetCurrentGameTime=function() return 7 end,IsStartmenu=function() return true end,
              ReloadSaveList=function() end,IsSaveListLoadingComplete=function() return true end}}
          require=function(name) assert(name=='ffi');return ffi end
          DebugError=function() end
          RegisterEvent=function() end
          SetScript=function() end
        ''')
        self.lua.execute(MUX)
        self.lua.execute(MAP_FRESH_CORE)
        # The real core, with the callbacks the probe hands it kept for the test.
        self.lua.execute('''
          local real=X4LAN_MAP_FRESH_CORE
          X4LAN_MAP_FRESH_CORE={client=function(callbacks) probe_callbacks=callbacks;return real.client(callbacks) end}
        ''')
        self.lua.execute(SOURCE)
        self.callbacks = self.lua.globals().probe_callbacks
        self.assertIsNotNone(self.callbacks, 'the probe did not arm the map refresh')

    def test_every_ten_digit_place_reaches_the_gate_exactly(self):
        for place in PLACES:
            self.callbacks.refresh(place)
        added = list(self.lua.globals().added.values())
        self.assertEqual(added, list(PLACES.values()))

    def test_the_diagnostic_row_asks_for_the_exact_place(self):
        for place in PLACES:
            self.callbacks.row(1, place)
        asked = list(self.lua.globals().asked_rows.values())
        self.assertEqual(asked, list(PLACES.values()))

    def test_two_places_above_32_bits_stay_two(self):
        self.callbacks.refresh('0100000001')
        self.callbacks.refresh('0200000001')
        first, second = self.lua.globals().added.values()
        self.assertNotEqual(first, second)


if __name__ == '__main__':
    unittest.main()
