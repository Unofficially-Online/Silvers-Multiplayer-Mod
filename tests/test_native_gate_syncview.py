"""The sync view (native_gate_sync_view, tools/dev/native_gate_syncview.lua; docs/NETPLAY.md "Sync view"): the relay's
NGSYNC as the gate keeps it (gate.sync_view's text) read into the verdict and the lines, the Ctrl+Shift+S overlay against
a stand-in of X4's view helper and frames (tests/test_native_gate_chat.py's FakeX4 widgets), the session page's
"Sync & network" section, and the defaults and overlay files that bring it into every session.

LuaJIT under lupa with stand-ins: this proves the code paths and the data, not X4's drawing or its keyboard."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(DEV))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_gate_defaults as defaults  # noqa: E402
from test_native_gate_chat import FakeX4  # noqa: E402

SYNCVIEW = (DEV / 'native_gate_syncview.lua').read_text(encoding='utf-8')
REPLAY = (DEV / 'native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
TOKEN_FREE = 'age_ms=400 count=12 refused=0 view='


def lua_list(t):
    return [t[i] for i in range(1, len(t) + 1)] if t is not None else []


class SyncView(unittest.TestCase):
    def setUp(self):
        lua = self.lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(FakeX4.SETUP)
        lua.execute("for name in ('text_positive text_error optionsmenu_cell_background'):gmatch('%S+') do "
                    "rawset(Color, name, {r = 1, g = 2, b = 3, a = 100, name = name}) end")
        lua.execute(REPLAY)
        lua.execute(SYNCVIEW)
        lua.execute('''
          sync_text = nil
          poll = {issued = 1200, completed = 1199}
          gate = {sync_view = function() return sync_text end, poll = function() return poll end,
                  ui_key = function(vk) return keystate[vk] or 0 end}
          X4LAN_SYNCVIEW.now = function() return clock end
          X4LAN_SYNCVIEW.in_game = function() return not in_menu end
          function GetCurTime() return 411.25 end
          X4LAN_SYNCVIEW.start{cfg = cfg or {native_gate_tick_hz = 30}, gate = gate, slot = 2, clients = 2, release = 'X4 Online 0.24.0'}
        ''')
        self.g = lua.globals()
        self.M = self.g.X4LAN_SYNCVIEW

    def texts(self):
        return [str(row.text) for row in lua_list(self.M.lines(self.M.read()))]

    def test_the_relays_verdict_digests_and_round_trips(self):
        self.assertIn('SYNC UNKNOWN', self.texts()[0])                      # an older relay sends no sync view
        self.g.sync_text = TOKEN_FREE + '1195|0|-|0|1:3fa9c1d2,2:3fa9c1d2|1:38,2:41|2|4'
        texts = self.texts()
        self.assertTrue(texts[0].startswith('IN SYNC'), texts)
        self.assertIn('1 200   compared 1 195   game 06:51.2', texts)
        self.assertIn('1:3fa9c1d2  2:3fa9c1d2', texts)                    # every client's digest of the compared step
        self.assertIn('player 2  digest 3fa9c1d2', texts)
        self.assertIn('window k 2   input delay 4 steps   relay', texts)
        self.assertTrue(any(t.startswith('1 Player 1') and t.endswith('38 ms') for t in texts), texts)
        self.assertTrue(any(t.startswith('2 Player 2') and t.endswith('41 ms') for t in texts), texts)
        self.assertIn('X4 Online 0.24.0', texts[-1])
        self.g.sync_text = TOKEN_FREE + '1300|7|1251|1|1:3fa9c1d2,2:77aa0011||-|-'
        self.assertEqual(self.texts()[0], 'OUT OF SYNC  since step 1 251  (mismatches 7)')
        self.g.sync_text = TOKEN_FREE + '1400|7|1251|0|1:3fa9c1d2,2:3fa9c1d2||-|-'
        self.assertIn('IN SYNC again', self.texts()[0])
        self.g.sync_text = 'age_ms=9000 count=12 refused=0 view=1400|0|-|0|||-|-'
        self.assertEqual(self.texts()[0], 'SYNC: no word from the relay for 9 s')
        self.assertIsNone(self.M.parse('nonsense'))

    def test_speed_and_frames_per_second(self):
        self.g.sync_text = TOKEN_FREE + '1195|0|-|0|1:aa,2:aa||-|-'
        self.g.clock = 10
        self.M.read()
        self.lua.execute('poll = {issued = 1230}; clock = 11; X4LAN_SYNCVIEW.frames = X4LAN_SYNCVIEW.frames + 60')
        texts = self.texts()
        self.assertIn('steps/s 30.0 / 30   fps 60', texts)

    def test_ctrl_shift_s_toggles_the_overlay_at_the_top_right(self):
        self.assertFalse(self.M.on)                                         # off by default
        self.M.update()
        self.assertFalse(self.M.shown)
        self.lua.execute('keystate[0x11] = -32768; keystate[0x10] = -32768; keystate[0x53] = -32768')
        self.M.update()
        self.M.update()                                                     # held: one toggle per press
        self.assertTrue(self.M.on)
        self.assertTrue(self.M.shown)
        props = self.M.frame.properties
        self.assertEqual(props.layer, 2)
        self.assertGreater(props.x, 1000)                                   # the top right of the HUD
        self.assertTrue(props.playerControls and props.keepHUDVisible)      # never takes the controls
        rows = [str(self.M.row_text(i)) for i in range(1, self.M.ROWS + 1)]
        self.assertTrue(rows[0].startswith('Sync     '), rows)
        first = next(i for i, row in enumerate(lua_list(self.M.rows), 1) if row.slot == 1)
        self.assertEqual(self.M.row_color(first).r, 190)                     # player 1's row in its colour (lime)
        self.assertEqual(self.M.row_color(first + 1).r, 165)                 # player 2's (violet)
        self.lua.execute('keystate = {}')
        self.M.update()
        self.lua.execute('keystate[0x11] = -32768; keystate[0x10] = -32768; keystate[0x53] = 1')
        self.M.update()
        self.lua.execute('keystate[0x53] = -32768')
        self.M.update()
        self.assertFalse(self.M.on)
        self.assertFalse(self.M.shown)
        self.assertIn('[X4LAN] SYNCVIEW_TOGGLE on=false by=key', lua_list(self.g.logs))

    def test_a_showcase_session_shows_it_from_the_start_and_not_over_the_start_menu(self):
        self.lua.execute("X4LAN_SYNCVIEW.start{cfg = {native_gate_sync_view = {overlay = true}}, gate = gate, slot = 1, clients = 2}")
        self.g.in_menu = True
        self.M.update()
        self.assertTrue(self.M.on)
        self.assertFalse(self.M.shown)
        self.g.in_menu = False
        self.M.update()
        self.assertTrue(self.M.shown)

    def test_the_session_page_section(self):
        lobby = (DEV / 'native_gate_lobby.lua').read_text(encoding='utf-8')
        self.lua.execute('X4LAN_CONFIG = {lobby = {session = true, files = {}}}')
        self.lua.execute(lobby)
        ui = self.g.X4LAN_MP_UI
        self.assertEqual(ui.SYNC_KEY, 'Ctrl+Shift+S')
        self.assertTrue(self.lua.eval('type(X4LAN_MP_UI.sync_rows)') == 'function')


class Defaults(unittest.TestCase):
    def test_every_session_has_it(self):
        self.assertIn('ui/native_gate_syncview.lua', defaults.UI_FILES)
        rows = (DEV / 'native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_sync_view',true,'@wire3'", rows)


if __name__ == '__main__':
    unittest.main()
