"""The sync view (native_gate_sync_view, tools/dev/native_gate_syncview.lua; docs/NETPLAY.md "Sync view"): the relay's
NGSYNC as the gate keeps it (gate.sync_view's text) read into the verdict and the lines, the Ctrl+Shift+S overlay against
a stand-in of X4's view helper and frames (tests/test_native_gate_chat.py's FakeX4 widgets), the session page's
"Sync & network" section, and the defaults and overlay files that bring it into every session.

LuaJIT under lupa with stand-ins: this proves the code paths and the data, not X4's drawing or its keyboard."""
from pathlib import Path
import re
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
          created_heights = {}
          local create = Helper.createFrameHandle
          Helper.createFrameHandle = function(menu, properties)
            created_heights[#created_heights + 1] = properties.height
            return create(menu, properties)
          end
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

    def test_the_first_differing_step_is_logged_once_for_the_launcher(self):
        self.g.logged = self.lua.table()
        self.lua.execute("DebugError = function(text) logged[#logged + 1] = text end")
        self.g.sync_text = TOKEN_FREE + '1195|0|-|0|1:3fa9c1d2,2:3fa9c1d2||-|-'
        self.M.read()
        self.g.sync_text = TOKEN_FREE + '1300|7|1251|1|2:77aa0011,1:3fa9c1d2||-|-'
        self.M.read()
        self.M.read()
        self.g.sync_text = TOKEN_FREE + '1400|7|1251|0|1:3fa9c1d2,2:3fa9c1d2||-|-'   # in sync again: the same first step
        self.M.read()
        rows = [row for row in lua_list(self.g.logged) if 'SYNCVIEW_OUT' in row]
        self.assertEqual(rows, ['[X4LAN] SYNCVIEW_OUT first=1251 compared=1300 mismatches=7 diverged=true '
                                'digests=1:3fa9c1d2,2:77aa0011'])
        # the launcher's reader of that row (netplay.SYNCVIEW_OUT)
        sys.path.insert(0, str(ROOT / 'src'))
        from lockstep.launcher import netplay
        found = netplay.SYNCVIEW_OUT.search('[=ERROR=] ' + rows[0])
        self.assertEqual(found.groups(), ('1251', '1300', '7', 'true', '1:3fa9c1d2,2:77aa0011'))

    def test_the_network_line_names_the_connection_never_an_address(self):
        """0.25.1: without the lobby's state (the session page not opened yet) the line was 'relay <the relay's IPv4>'."""
        self.lua.execute("X4LAN_SYNCVIEW.start{cfg = {native_gate_tick_hz = 30, native_gate_relay_host = '198.51.100.23', "
                         "port = 47000}, gate = gate, slot = 2, clients = 2}")
        self.g.sync_text = TOKEN_FREE + '1195|0|-|0|1:3fa9c1d2,2:3fa9c1d2|1:38,2:41|2|4'
        texts = self.texts()
        self.assertIn('window k 2   input delay 4 steps   relay', texts)
        self.assertFalse([t for t in texts if '198.51' in t or '47000' in t], texts)
        self.assertEqual(self.M.address(), '198.51.100.23:47000')   # only for the session page's Show
        mode = self.M.mode_text
        self.assertEqual(mode(None), 'relay')
        self.assertEqual(mode(self.lua.eval("{mode = 'direct', mapping = 'upnp'}")), 'direct')
        self.assertEqual(mode(self.lua.eval("{mode = 'lan'}")), 'LAN')
        self.assertEqual(mode(self.lua.eval("{mode = 'relay', region = 'eu-west'}")), 'relay (eu-west)')
        for region in ('203.0.113.5', '10.0.0.5:47000', 'host.example.org', 'x' * 40):   # anything like an address: dropped
            self.assertEqual(mode(self.lua.eval("{mode = 'relay', region = %r}" % region)), 'relay', region)
        self.lua.execute("X4LAN_SYNCVIEW.network = function() return {mode = 'direct', ping_ms = 30} end")
        self.assertIn('window k 2   input delay 4 steps   direct', self.texts())
        self.lua.execute("X4LAN_SYNCVIEW.network = function() error('the lobby state broke') end")
        self.assertIn('window k 2   input delay 4 steps   relay', self.texts())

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
        self.assertEqual(props.layer, 1)                                   # X4's help text layer (not 2: the top bar's)
        self.assertGreater(props.x, 1000)                                   # the top right of the HUD
        self.assertTrue(props.playerControls and props.keepHUDVisible)      # never takes the controls
        # made as tall as the view (X4 caps a table's visible height at its frame's), then as tall as its 14 rows
        self.assertGreaterEqual(self.g.created_heights[1], 14 * self.M.ROW_HEIGHT)
        self.assertEqual(props.height, self.M.frame.tables[1].getVisibleHeight(self.M.frame.tables[1]) + 4)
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

    def on(self):
        self.lua.execute("X4LAN_SYNCVIEW.on = true")
        self.M.update()

    def test_the_box_shows_beside_x4s_top_bar_and_gives_way_to_a_help_text(self):
        # X4's TopLevelMenu, the HUD's top bar, holds layer 2 in every flight (menu_toplevel.lua): 0.24.1's box (layer 2)
        # was shown once at the load and never again; on layer 1 the two stand side by side.
        self.lua.execute("View.registerMenu('Helper2', 'toplevel', nil, nil, {[2] = true}, 'TopLevelMenu', {})")
        self.on()
        self.assertTrue(self.M.shown)
        self.assertIn('Helper2/toplevel/TopLevelMenu', lua_list(self.g.registered))
        self.assertIn('Helper1/syncview/X4LanSyncView', lua_list(self.g.registered))
        # a help text takes layer 1 (X4's HelpTextMenu): the box gives way and comes back once it is gone
        self.lua.execute("View.registerMenu('Helper1', 'helptext', nil, nil, {[1] = true}, 'HelpTextMenu', {})")
        self.M.update()
        self.assertFalse(self.M.shown)
        self.M.update()
        self.assertFalse(self.M.shown)                                      # not over the help text
        self.lua.execute("View.unregisterMenu('Helper1')")
        self.M.update()
        self.assertTrue(self.M.shown)
        self.M.status()
        row = [str(r) for r in lua_list(self.g.logs) if 'SYNCVIEW_STATUS' in str(r)][-1]
        self.assertIn('layer=1:ours view=2/5', row)

    def test_a_menu_that_needs_every_frame_is_not_refused_because_of_the_box(self):
        self.on()
        self.assertTrue(self.M.shown)
        # four frames of a menu beside the top bar: the box's registration would leave one too few
        self.lua.execute("View.registerMenu('Helper2', 'toplevel', nil, nil, {[2] = true}, 'TopLevelMenu', {})")
        self.lua.execute("View.registerMenu('Helper4', 'big', nil, nil, {[3] = true, [4] = true, [5] = true, [6] = true}, 'BigMenu', {})")
        self.assertIn('Helper4/big/BigMenu', lua_list(self.g.registered))
        self.assertFalse(self.M.shown)
        self.assertTrue(any('SYNCVIEW_YIELD view=Helper4 frames=4' in str(r) for r in lua_list(self.g.logs)))
        self.M.update()
        self.assertFalse(self.M.shown)                                      # no room: not built every frame either
        self.assertFalse(any('SYNCVIEW_FRAME_ERROR' in str(r) for r in lua_list(self.g.logs)))
        self.lua.execute("View.unregisterMenu('Helper4')")
        self.M.update()
        self.assertTrue(self.M.shown)

    def test_the_shown_box_is_updated_when_its_lines_change(self):
        # X4 reads a function cell when its frame is updated: 0.24.1's box kept its first frame's numbers (live 2 Dec)
        self.g.clock = 0
        self.on()
        frame = self.M.frame
        self.assertTrue(self.M.shown)
        shown = frame.updates
        self.M.update()                                                    # no new read, the same lines: no update
        self.assertEqual(frame.updates, shown)
        self.g.sync_text = TOKEN_FREE + '1195|0|-|0|1:3fa9c1d2,2:3fa9c1d2|1:38,2:41|2|4'
        self.lua.execute('poll = {issued = 1230}')
        self.g.clock = 2
        self.M.update()
        self.assertEqual(frame.updates, shown + 1)
        self.assertTrue(str(self.M.row_text(1)).startswith('Sync     IN SYNC'))
        # every row fits the box: cut at its width in characters
        self.assertLessEqual(max(len(str(self.M.row_text(i))) for i in range(1, self.M.ROWS + 1)), self.M.cols)

    def test_the_session_page_section(self):
        lobby = (DEV / 'native_gate_lobby.lua').read_text(encoding='utf-8')
        self.lua.execute('X4LAN_CONFIG = {lobby = {session = true, files = {}}}')
        self.lua.execute(lobby)
        ui = self.g.X4LAN_MP_UI
        self.assertEqual(ui.SYNC_KEY, 'Ctrl+Shift+S')
        self.assertTrue(self.lua.eval('type(X4LAN_MP_UI.sync_rows)') == 'function')


class EveryFrame(unittest.TestCase):
    """The 2 Dec crash (showcase take dz_svtest4: X4 exited 0xC00000FD a minute into its start menu with the box on).
    0.24.1's overlay ran require('ffi') and ffi.cdef('bool IsStartmenu(void);') in every frame while it was on. Live on
    X4 9.00 (start menu, 120 frames a second): require('ffi') in every frame alone ends X4 with a stack overflow after
    7,100..8,300 frames, at the same count as the 0.24.1 file; the cdef alone does not crash, but every declaration made
    again takes a new entry of LuaJIT's ctype table (65,536 for the UI state) until "table overflow" refuses every new FFI
    type, X4's own menus' too. The probe's frame() did the same cdef in every frame of the start menu's wait.

    The overlay below runs in lupa's LuaJIT 2.1 with its real FFI under a counting require: X4's crash itself cannot be
    reproduced here (it is X4's require), only that nothing of it happens per frame any more."""

    FILL = "tonumber(tostring(require('ffi').typeof('struct { int x; }')):match('struct (%d+)'))"

    def test_luajit_takes_an_entry_for_every_declaration_made_again(self):
        lua = LuaRuntime(unpack_returned_tuples=True)
        before = lua.eval(self.FILL)
        lua.execute("local ffi = require('ffi') for i = 1, 1000 do pcall(ffi.cdef, 'bool IsStartmenu(void);') end")
        self.assertGreaterEqual(lua.eval(self.FILL) - before, 1000)
        # ...until the table is full: then any new type fails, X4's own menus' included
        why = lua.eval("(function() local ffi = require('ffi') for i = 1, 70000 do "
                       "local ok, why = pcall(ffi.cdef, 'bool IsStartmenu(void);') if not ok then return why end end end)()")
        self.assertEqual(why, 'table overflow')
        self.assertFalse(lua.eval("(pcall(require('ffi').new, 'int[3]'))"))

    def overlay(self):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(FakeX4.SETUP)
        lua.execute(REPLAY)
        lua.execute(SYNCVIEW)
        lua.execute('''
          gate = {sync_view = function() return nil end, poll = function() return {issued = 0} end,
                  ui_key = function(vk) return 0 end}
          declared, required, in_menu = 0, 0, true
          local real, real_require = require('ffi'), require
          -- the real FFI with X4's IsStartmenu stood in (lupa's process has no such export); require and cdef counted
          local standin = {typeof = real.typeof, C = {IsStartmenu = function() return in_menu end},
            cdef = function(...) declared = declared + 1 return real.cdef(...) end}
          require = function(name)
            if name == 'ffi' then required = required + 1 return standin end
            return real_require(name)
          end
          X4LAN_SYNCVIEW.now = function() return clock end
          X4LAN_SYNCVIEW.start{cfg = {native_gate_sync_view = {overlay = true}, native_gate_tick_hz = 30}, gate = gate,
            slot = 1, clients = 2}
        ''')
        return lua, lua.globals().X4LAN_SYNCVIEW

    def test_the_overlay_on_for_100000_frames_requires_and_declares_once(self):
        lua, M = self.overlay()
        self.assertIsNone(M.in_game)                                   # X4's own start menu check, not a stand-in
        lua.execute('X4LAN_SYNCVIEW.update()')
        start = M.ctypes()
        # 70,000 frames over the start menu (0.24.1's file: X4 gone after ~8,000), then 30,000 in the game, box shown
        lua.execute('''
          for i = 1, 100000 do
            in_menu = i <= 70000
            clock = i / 120
            X4LAN_SYNCVIEW.update()
          end
        ''')
        g = lua.globals()
        self.assertEqual(g.required, 1)                                # require('ffi') once, at the first frame
        self.assertEqual(g.declared, 2)                                # IsStartmenu and GetTextWidth, once each
        self.assertTrue(M.shown)                                       # shown once over the game, not over the menu
        rows = [str(r) for r in lua_list(g.logs) if 'SYNCVIEW_STATUS' in str(r)]
        self.assertEqual(len(rows), 14, rows)                          # at the start, then once a minute (833 s)
        self.assertIn('fps=120', rows[1])
        fills = [int(r.split('ctypes=')[1].split()[0]) for r in rows]
        self.assertLessEqual(fills[-1] - fills[0], 2 * len(rows))      # only the rows' own reads (2 entries each)
        self.assertLessEqual(M.ctypes() - start, 2 * len(rows) + 2)
        self.assertFalse(any('table overflow' in str(r) for r in lua_list(g.logs)))

    def test_the_code_of_every_frame_neither_requires_nor_declares(self):
        """The per-frame paths of the probe and the HUD boxes (static: lupa cannot run the probe)."""
        def body(text, head, closing):
            lines = text.split('\n')
            start = next(i for i, line in enumerate(lines) if line.startswith(head))
            end = next(i for i in range(start + 1, len(lines)) if lines[i] == closing)
            return '\n'.join(lines[start:end + 1])
        probe = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
        chat = (DEV / 'native_gate_chat.lua').read_text(encoding='utf-8')
        paths = {'probe frame()': body(probe, 'local function frame()', 'end'),
                 'probe onUpdate': body(probe, "SetScript('onUpdate',function()", 'end)'),
                 'sync view update': body(SYNCVIEW, 'function M.update()', 'end'),
                 'sync view in_game': body(SYNCVIEW, 'local function in_game()', 'end'),
                 'sync view status': body(SYNCVIEW, 'function M.status()', 'end'),
                 'chat update': body(chat, 'function M.update()', 'end'),
                 'chat in_game': body(chat, 'local function in_game()', 'end')}
        for name, code in paths.items():
            self.assertGreater(code.count('\n'), 5, name)
            self.assertNotIn('cdef', code, name)
            self.assertIsNone(re.search(r"\brequire\s*[('\"]|pcall\(\s*require\b", code), name)   # a call, not the word
        self.assertEqual(probe.count("'int64_t GetCurrentUTCDataTime(void);'"), 1)   # at the probe's top, once
        top = probe.index("pcall(ffi.cdef,'int64_t GetCurrentUTCDataTime(void);')")
        self.assertLess(top, probe.index('local function frame()'))


class Defaults(unittest.TestCase):
    def test_every_session_has_it(self):
        self.assertIn('ui/native_gate_syncview.lua', defaults.UI_FILES)
        rows = (DEV / 'native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_sync_view',true,'@wire3'", rows)


if __name__ == '__main__':
    unittest.main()
