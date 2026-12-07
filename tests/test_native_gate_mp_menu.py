"""The in-session multiplayer menu (tools/dev/native_gate_probe.lua, native_gate_mp_menu): its block runs against a fake
X4 options menu that draws its pages as X4's gameoptions.lua does (X4's UI has no debug library)."""
from pathlib import Path
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
PROBE = (ROOT / 'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
START = PROBE.index('-- In-session multiplayer menu')
END = PROBE.index("SetScript('onUpdate',function()", START)
BLOCK = PROBE[START:END]

SETUP = r"""
logs, stops, active = {}, 0, 1
gate = {poll=function() return {active=active, issued=1830} end, stop=function() stops=stops+1; active=0; return true end}
cfg = {slot='p2', native_gate_tick_hz=30, host='127.0.0.1', port=47000}
clients = 2
function log(text) logs[#logs+1]=text end
-- The lobby's side: DebugError rows are the requests; loadfile serves files[path] (the state file or a helper's pipe).
requests, files, opened, refreshes = {}, {}, {}, 0
function DebugError(text) requests[#requests+1]=text end
function loadfile(path)
  opened[#opened+1]=path
  if not files[path] then return nil, 'cannot open '..path end
  return loadstring(files[path])
end
-- As X4's gameoptions.lua: a local option table, the page function draws a page's rows through the row function, the
-- submenu handler draws any page the table holds.
local config = {optionDefinitions={main={{id='continue'},{id='multiplayer'},{id='line'},{id='settings'},{id='quit'}},
  multiplayer={name='Multiplayer', {id='multiplayer_server'}, {id='lobby'}}}}
local options = {name='OptionsMenu', isStartmenu=false}
drawn = {}
function options.displayOption(ftable, option) drawn[#drawn+1]=option end
function options.displayOptions(p)
  options.currentOption=p; drawn={}
  for _,o in ipairs(config.optionDefinitions[p]) do options.displayOption({}, o) end
end
function options.submenuHandler(p) if config.optionDefinitions[p] then options.displayOptions(p) end end
function options.refresh() refreshes=refreshes+1; options.submenuHandler(options.currentOption) end
Menus = {{name='MapMenu'}, options}
menu = options
"""
STATE_FILE = './extensions/x4_lan_lab/lobby/state.lua'
STATE = ("return {stamp = 7, phase = 'session', lines = {'You are player 2 of 2.'}, code = 'K7QX-3FNA', "
         "network = {mode = 'direct', mapping = 'upnp', public_ip_known = true, ping_ms = 38}, "
         "players = {{slot = 1, ready = true, host = true}, {slot = 2, ready = true}}}")


class MpMenu(unittest.TestCase):
    def run_block(self, setup=SETUP, cfg_extra=''):
        lua = LuaRuntime()
        # the probe's session clock in start-rate steps (ticklog.save_clock): the step at a fixed rate, unless a test moves it
        lua.execute('ticklog = {save_clock = function(tick) return clock or tick end}')
        lua.execute(setup + cfg_extra)
        install, state, line, leave, tick = lua.execute(
            BLOCK + '\nreturn mp_menu.install, mp_menu, mp_menu.line, mp_menu.leave, mp_menu.tick')
        self.tick = tick
        return lua, install, state, line, leave

    def rows(self, g):
        return [g.drawn[i] for i in range(1, len(g.drawn) + 1)]

    def requests(self, g):
        return [g.requests[i] for i in range(1, len(g.requests) + 1)]

    def opened(self, g):
        return [g.opened[i] for i in range(1, len(g.opened) + 1)]

    def ticks(self, n):
        for _ in range(n):
            self.tick()

    def test_lobby_state_players_code_network_refresh_and_leave(self):
        lua, install, state, line, leave = self.run_block(cfg_extra="; cfg.lobby = {files = {}, session = true}")
        g = lua.globals()
        g.files[STATE_FILE] = STATE
        install()
        g.menu.submenuHandler('x4lan_mp')
        rows = self.rows(g)
        self.assertEqual([r.id for r in rows], ['header'] * 5 + ['x4lan_mp_network', 'x4lan_mp_copy', 'header',
                                                                 'x4lan_mp_player1', 'x4lan_mp_player2', 'line', 'x4lan_mp_leave',
                                                                 'header', 'x4lan_mp_report_names', 'x4lan_mp_report'])
        self.assertEqual(rows[0].name(), 'You are player 2 of 2')     # the lines of before stay
        self.assertEqual([r.name for r in rows[5:10]], ['Connection: direct (UPnP), ping 38 ms', 'Join code: K7QX-3FNA',
                                                        'Players', 'Player 1 (host)', 'Player 2 (you)'])
        rows[6].callback()
        self.assertEqual(self.requests(g)[-1], '[X4LAN] LOBBY REQUEST COPY')
        # while the page is open the state is read every few seconds; the page is drawn again when it changed
        reads = self.opened(g).count(STATE_FILE)
        self.ticks(149)
        self.assertEqual(self.opened(g).count(STATE_FILE), reads)
        self.ticks(1)
        self.assertEqual((self.opened(g).count(STATE_FILE), g.refreshes), (reads + 1, 0))   # the same stamp: not drawn again
        g.files[STATE_FILE] = "return {stamp = 8, phase = 'session', code = 'K7QX-3FNA', network = {mode = 'relay', ping_ms = 81.6}, " \
                              "players = {{slot = 1, host = true}, {slot = 2}, {slot = 3}}}"
        self.ticks(150)
        self.assertEqual(g.refreshes, 1)
        rows = self.rows(g)
        self.assertEqual(rows[5].name, "Connection: through the server's relay, ping 82 ms")
        self.assertEqual([r.id for r in rows].count('x4lan_mp_player3'), 1)
        g.files[STATE_FILE] = 'return {stamp = 9, pha'             # being replaced: the last state stays
        self.ticks(150)
        self.assertEqual((g.refreshes, self.rows(g)[5].name), (1, "Connection: through the server's relay, ping 82 ms"))
        # a closed page reads nothing
        g.menu.submenuHandler('main')
        reads = self.opened(g).count(STATE_FILE)
        self.ticks(300)
        self.assertEqual(self.opened(g).count(STATE_FILE), reads)
        # Leave: the gate stops and the launcher hears LEAVE
        leave()
        self.assertEqual(g.stops, 1)
        self.assertEqual(self.requests(g)[-1], '[X4LAN] LOBBY REQUEST LEAVE')
        leave()
        self.assertEqual(self.requests(g).count('[X4LAN] LOBBY REQUEST LEAVE'), 1)

    def test_a_steam_started_session_asks_the_helpers_pipes(self):
        lua, install, state, line, leave = self.run_block(cfg_extra="; cfg.lobby = {pipe = 'x4mp-t'}")
        g = lua.globals()
        pipe = '\\\\.\\pipe\\x4mp-t-'
        for name in ['state', 'tbegin', 'tend'] + ['t' + digit for digit in '0123456789abcdef']:
            g.files[pipe + name] = STATE   # the helper answers every open with the state
        install()
        g.menu.submenuHandler('x4lan_mp')
        rows = self.rows(g)
        self.assertEqual(rows[6].name, 'Join code: K7QX-3FNA')
        rows[6].callback()
        leave()

        def spelled(text):   # begin, one open per hex digit of the request's bytes, end
            return [pipe + 'tbegin'] + [pipe + 't' + digit for digit in text.encode().hex()] + [pipe + 'tend']
        self.assertEqual(self.opened(g), [pipe + 'state'] + spelled('COPY') + spelled('LEAVE'))
        # no helper: a request stops at its begin (tried a few times at once)
        g.files[pipe + 'tbegin'] = None
        count = len(self.opened(g))
        rows[6].callback()
        self.assertEqual(self.opened(g)[count:], [pipe + 'tbegin'] * 100)

    def test_a_row_that_fails_is_left_out(self):
        failing = SETUP.replace('function options.displayOption(ftable, option) drawn[#drawn+1]=option end',
                                "function options.displayOption(ftable, option)\n"
                                "  if option.id == 'x4lan_mp_copy' then error('no buttons today') end\n"
                                "  drawn[#drawn+1]=option\nend")
        self.assertNotEqual(failing, SETUP)
        lua, install, *_ = self.run_block(failing, cfg_extra="; cfg.lobby = {files = {}, session = true}")
        g = lua.globals()
        g.files[STATE_FILE] = STATE
        install()
        g.menu.submenuHandler('x4lan_mp')
        self.assertNotIn('x4lan_mp_copy', [r.id for r in self.rows(g)])
        self.assertIn('x4lan_mp_leave', [r.id for r in self.rows(g)])
        logs = [g.logs[i] for i in range(1, len(g.logs) + 1)]
        self.assertTrue(any(t.startswith('MP_MENU_DRAW_ERROR x4lan_mp_copy') for t in logs), logs)

    def test_the_sound_watch_counts_each_start_of_a_listed_sound(self):
        """native_gate_sound_watch (diagnostic, read only): a SOUND_WATCH row when a listed sound starts to play, not
        again while that voice plays on; gate.sound_census every 6 frames; other sounds are not counted."""
        lua, *_ = self.run_block(cfg_extra="""
cfg.native_gate_sound_watch = {'ui_notification_player_alert_07'}
ticklog.write = function(text) logs[#logs+1] = text end
census = ''
gate.sound_census = function(max) return census end
""")
        g = lua.globals()
        alert = 'n=2 play=2 s2=1 s3=1 bad=0 cls=- v=ui_notification_player_alert_07:2:0:0:0:1:-1:1:0:1:0:-1:1'
        other = 'n=1 play=1 s2=1 s3=0 bad=0 cls=- v=engine_loop:3:1:0:5a1:1:-1:1:0:1:0:30:0.5'

        def frames(text, n):
            g.census = text
            for _ in range(n):
                g.X4LAN_SOUND_WATCH.update()
        frames(other, 12)
        frames(alert, 24)    # one start, playing on over four samples
        frames(other, 12)
        frames(alert, 6)     # a second start
        rows = [r for r in (g.logs[i] for i in range(1, len(g.logs) + 1)) if r.startswith('SOUND_WATCH ')]
        self.assertEqual([r.split(' start=')[1] for r in rows],
                         ['ui_notification_player_alert_07 emitter=0 n=1', 'ui_notification_player_alert_07 emitter=0 n=2'])
        self.assertTrue(any(r.startswith('SOUND_WATCH_STATUS tick=1830 ui_notification_player_alert_07=') for r in
                            (g.logs[i] for i in range(1, len(g.logs) + 1))))

    def test_the_onupdate_handler_runs_the_menu_tick(self):
        handler = PROBE[END:PROBE.index('\nend)\n', END)]
        self.assertIn('pcall(mp_menu.tick)', handler)
        self.assertLess(handler.index('if not mp_menu then'), handler.index('pcall(mp_menu.tick)'))

    def test_the_whole_probe_compiles(self):
        """LuaJIT allows 200 local variables per function; the probe's main function is close to it."""
        compiles, why = LuaRuntime(unpack_returned_tuples=True).eval(
            'function(source) local chunk, why = loadstring(source, "=native_gate_probe.lua") return chunk ~= nil, why end')(PROBE)
        self.assertTrue(compiles, why)

    def test_entry_before_settings_page_rows_and_leave(self):
        lua, install, state, line, leave = self.run_block()
        install()
        g = lua.globals()
        self.assertTrue(state.installed)
        g.menu.displayOptions('main')
        ids = [g.drawn[i].id for i in range(1, len(g.drawn) + 1)]
        self.assertEqual(ids, ['continue', 'multiplayer', 'line', 'x4lan_mp', 'settings', 'quit'])
        entry = g.drawn[4]
        self.assertEqual((entry.name, entry.submenu), ('Multiplayer session', 'x4lan_mp'))
        g.menu.submenuHandler(entry.submenu)   # selecting the entry
        self.assertEqual(g.menu.currentOption, 'x4lan_mp')
        rows = [g.drawn[i] for i in range(1, len(g.drawn) + 1)]
        self.assertEqual([r.id for r in rows], ['header'] * 5 + ['line', 'x4lan_mp_leave'])   # the stock rows replaced
        self.assertEqual(rows[0].name(), 'You are player 2 of 2')
        self.assertEqual(line(2), 'Step 1830 (game time 1:01)')
        lua.execute('clock = 2745')   # the step rate went down (native_gate_tick_dynamic): the same steps took longer
        self.assertEqual(line(2), 'Step 1830 (game time 1:31)')
        lua.execute('clock = nil')
        self.assertTrue(line(3).startswith('In the session'))
        self.assertEqual(line(4), 'Connection: relay')   # the connection's kind, never the relay's address
        g.menu.displayOptions(g.menu.currentOption)   # a refresh draws the page again
        self.assertEqual(len(g.drawn), 7)
        g.menu.submenuHandler('multiplayer')   # the stock page itself is unchanged
        self.assertEqual([g.drawn[i].id for i in range(1, len(g.drawn) + 1)], ['multiplayer_server', 'lobby'])
        button = rows[-1]
        self.assertEqual((button.valuetype, button.value), ('button', 'Leave'))
        self.assertTrue(button.selectable())
        button.callback()
        button.callback()   # a second click does nothing
        self.assertEqual(g.stops, 1)
        self.assertTrue(line(3).startswith('You left the session'))
        self.assertFalse(button.selectable())
        logs = [g.logs[i] for i in range(1, len(g.logs) + 1)]
        self.assertTrue(any(t.startswith('MP_MENU_INSTALLED rows=7') for t in logs), logs)
        self.assertTrue(any(t.startswith('MP_MENU_LEAVE stopped=true tick=1830') for t in logs), logs)
        install()   # once only
        g.menu.displayOptions('main')
        self.assertEqual(len(g.drawn), 6)

    def test_waits_for_the_menu_refuses_without_its_functions_and_can_be_off(self):
        lua, install, state, *_ = self.run_block(SETUP.replace("Menus = {{name='MapMenu'}, options}", 'Menus = nil'))
        install()
        self.assertFalse(state.installed)
        lua.execute("Menus = {{name='OptionsMenu'}}")
        install()
        self.assertFalse(state.installed)
        self.assertEqual(lua.globals().logs[1], 'MP_MENU_REFUSED why=no_menu_functions')
        lua, install, state, *_ = self.run_block(cfg_extra='; cfg.native_gate_mp_menu = false')
        install()
        self.assertFalse(state.installed)
        g = lua.globals()
        g.menu.displayOptions('main')
        self.assertEqual(len(g.drawn), 5)



# The session's end (docs/MULTIPLAYER-PAGE.md, "When the session ends"): X4's pause, its start menu flag, OpenMenu and the
# defaults module's info line as the block reaches them.
ENDED = r"""
paused, pauses, menus_opened, startmenu, notices, relaying = false, 0, {}, false, {}, {}
UI_LUA_RELAYING = false
function Pause() pauses = pauses + 1; relaying[#relaying+1] = UI_LUA_RELAYING; paused = true end
function OpenMenu(name, param) menus_opened[#menus_opened+1] = name..':'..tostring(param); options.shown = true; options.submenuHandler(param) end
function QuitGame() quits = (quits or 0) + 1 end
local fakeffi = {cdef = function() end, C = {IsGamePaused = function() return paused end, IsStartmenu = function() return startmenu end,
                                         GetCurrentUTCDataTime = function() return utcnow end}}
local real_require = require
require = function(name) if name == 'ffi' then return fakeffi end return real_require(name) end
X4LAN_NATIVE_GATE_DEFAULTS = {notice = function(text) notices[#notices+1] = text end}
ticklog = {save_clock = function(tick) return tick end}
"""


class SessionEnd(unittest.TestCase):
    def run_block(self, extra='', setup=SETUP):
        lua = LuaRuntime()
        lua.execute(setup + ENDED + extra)
        install, state, end_tick = lua.execute(BLOCK + '\nreturn mp_menu.install, mp_menu, mp_menu.ended_tick')
        return lua, install, state, end_tick

    def logs(self, g):
        return [g.logs[i] for i in range(1, len(g.logs) + 1)]

    def test_a_stop_pauses_opens_the_ended_page_and_keeps_both(self):
        # the HUD's top-level tab is open (as nearly always in flight): it does not hold the page back
        lua, install, state, end_tick = self.run_block("; cfg.lobby = {files = {}, session = true}; "
                                                       "Menus[#Menus+1] = {name = 'TopLevelMenu', shown = true}")
        g = lua.globals()
        install()
        g.ticklog.session_ended('stop', 193)
        g.ticklog.session_ended('error', 0)   # once: the first end stays
        ended = [t for t in self.logs(g) if t.startswith('SESSION_ENDED ')]
        self.assertEqual(ended, ['SESSION_ENDED slot=p2 cause=stop reason=193 tick=1830 text=Your game did not keep up with '
                                 'the others, so the session went on without it.'])
        self.assertEqual([g.requests[i] for i in range(1, len(g.requests) + 1)], ['[X4LAN] LOBBY REQUEST LEAVE'])
        self.assertEqual(len(g.notices), 1)
        self.assertIn('The game is paused', g.notices[1])
        end_tick()
        self.assertEqual((g.pauses, g.relaying[1]), (1, True))   # past the UI write guard
        self.assertEqual(g.UI_LUA_RELAYING, False)
        self.assertEqual([g.menus_opened[i] for i in range(1, len(g.menus_opened) + 1)], ['OptionsMenu:x4lan_mp'])
        self.assertIn('SESSION_ENDED_MENUS shown=TopLevelMenu', self.logs(g))
        rows = [g.drawn[i] for i in range(1, len(g.drawn) + 1)]
        self.assertEqual([r.id for r in rows], ['header', 'header', 'header', 'line', 'x4lan_mp_page', 'x4lan_mp_quit',
                                                'header', 'x4lan_mp_report_names', 'x4lan_mp_report'])
        self.assertEqual([rows[0].name, rows[1].name], ['The multiplayer session has ended.',
                                                        'Your game did not keep up with the others, so the session went on without it.'])
        for _ in range(MP_CHECK):
            end_tick()
        self.assertIn('SESSION_PAUSED paused=true', self.logs(g))
        self.assertIn('SESSION_ENDED_PAGE shown page=x4lan_mp menu=true', self.logs(g))
        # a menu's Unpause (or no guard): paused again at the next frame
        g.paused = False
        end_tick()
        self.assertEqual((g.pauses, g.paused), (2, True))
        # the player's own menu (the map) holds the page back while it is open
        g.menu.shown = None
        lua.execute("Menus[#Menus+1] = {name = 'MapMenu', shown = true}")
        for _ in range(400):
            end_tick()
        self.assertEqual(len(g.menus_opened), 1)
        lua.execute('Menus[#Menus].shown = nil')
        # the page closed: it opens again once no menu was open for a few seconds
        for _ in range(299):
            end_tick()
        self.assertEqual(len(g.menus_opened), 1)
        end_tick()
        self.assertEqual(len(g.menus_opened), 2)
        # the ways out
        rows = {g.drawn[i].id: g.drawn[i] for i in range(1, len(g.drawn) + 1)}
        rows['x4lan_mp_report'].callback()                  # Send report on the ended page
        self.assertEqual(g.requests[len(g.requests)], '[X4LAN] LOBBY REQUEST REPORT|0|ended|')
        rows['x4lan_mp_quit'].callback()
        self.assertEqual(g.quits, 1)
        self.assertIn('SESSION_LEAVE slot=p2 to=quit', self.logs(g))
        rows['x4lan_mp_page'].callback()
        self.assertIn('SESSION_LEAVE slot=p2 to=page', self.logs(g))

    def test_back_in_the_start_menu_after_the_game_the_entry_leads_back_to_the_page(self):
        """3 Dec 2026: a player left the game by X4's own Exit to the main menu; the UI state X4 built there runs the
        session's config (the lobby's session branch: X4LAN_LOBBY_AFTER_LOAD) and its main menu had no Multiplayer entry.
        It has one now, the page's ended view: Back to the Multiplayer page (X4 starts again on it) and Quit X4."""
        setup = SETUP.replace("isStartmenu=false", "isStartmenu=true")
        lua, install, state, end_tick = self.run_block("; cfg.lobby = {files = {}, session = true}; X4LAN_LOBBY_AFTER_LOAD = true"
                                                       "; cfg.native_gate_arm_at = 1000; utcnow = 1600", setup=setup)
        g = lua.globals()
        g.startmenu = True
        install()
        g.menu.displayOptions('main')
        entries = [g.drawn[i] for i in range(1, len(g.drawn) + 1)]
        self.assertEqual([e.id for e in entries], ['continue', 'multiplayer', 'line', 'x4lan_mp', 'settings', 'quit'])
        self.assertEqual(entries[3].name, 'Multiplayer')
        self.assertIsNone(state.ended)                       # nothing is said or done before the player opens it
        g.menu.submenuHandler('x4lan_mp')
        rows = [g.drawn[i] for i in range(1, len(g.drawn) + 1)]
        self.assertEqual([r.id for r in rows][:6], ['header', 'header', 'header', 'line', 'x4lan_mp_page', 'x4lan_mp_quit'])
        self.assertEqual([r.name for r in rows[:3]], ['Your multiplayer game is over in this X4.',
                                                      'A new game needs X4 started again in its multiplayer profile.',
                                                      'Back to the Multiplayer page does that now.'])
        self.assertFalse([t for t in self.logs(g) if t.startswith('SESSION_ENDED')])   # no second end, no LEAVE
        self.assertEqual(len(g.requests), 0)
        end_tick()
        self.assertEqual(g.pauses, 0)                         # no game to pause here
        rows[4].callback()
        self.assertIn('SESSION_LEAVE slot=p2 to=page', self.logs(g))
        self.assertEqual(g.quits, 1)

    def test_the_start_menu_before_the_load_and_test_clients_get_no_entry(self):
        setup = SETUP.replace("isStartmenu=false", "isStartmenu=true")
        for extra in ("; cfg.lobby = {files = {}, session = true}",   # the page's own UI state, the probe waiting to load
                      "; X4LAN_LOBBY_AFTER_LOAD = true",             # no lobby: a test client
                      # the session's config at X4's first start menu (the join was made before X4 got there, live check
                      # 3 Dec 2026): before the load second the game is still to come, no entry that says it is over
                      "; cfg.lobby = {files = {}, session = true}; X4LAN_LOBBY_AFTER_LOAD = true"
                      "; cfg.native_gate_arm_at = 1000; utcnow = 990"):
            lua, install, state, end_tick = self.run_block(extra, setup=setup)
            g = lua.globals()
            install()
            g.menu.displayOptions('main')
            self.assertEqual([g.drawn[i].id for i in range(1, len(g.drawn) + 1)],
                             ['continue', 'multiplayer', 'line', 'settings', 'quit'], extra)

    def test_not_in_the_start_menu_and_without_the_page_the_info_line_again(self):
        lua, install, state, end_tick = self.run_block()
        g = lua.globals()
        g.startmenu = True
        install()
        g.ticklog.session_ended('error', 0)
        for _ in range(10):
            end_tick()
        self.assertEqual((g.pauses, len(g.menus_opened)), (0, 0))   # the start menu: nothing to pause
        g.startmenu = False
        end_tick()
        rows = [g.drawn[i] for i in range(1, len(g.drawn) + 1)]
        self.assertEqual([r.id for r in rows], ['header', 'header', 'header', 'line', 'x4lan_mp_quit'])   # no lobby: Quit only
        self.assertEqual(rows[1].name, 'This game ran into something the multiplayer mod cannot handle yet, so it stopped taking part.')
        # the options menu refused (no page): the pause, and the info line every few seconds
        lua, install, state, end_tick = self.run_block(setup=SETUP.replace("Menus = {{name='MapMenu'}, options}", 'Menus = nil'))
        g = lua.globals()
        install()
        g.ticklog.session_ended('stop', 1)
        for _ in range(601):
            end_tick()
        self.assertEqual((g.pauses, len(g.menus_opened)), (1, 0))
        self.assertEqual(len(g.notices), 3)   # at the end, and twice from the frame (frames 1 and 601)
        self.assertIn('The session was ended for every player', g.notices[2])

    def test_leave_ends_the_session_on_this_client(self):
        lua, install, state, end_tick = self.run_block('; cfg.lobby = {files = {}, session = true}')
        g = lua.globals()
        install()
        state.leave()
        self.assertEqual(g.stops, 1)
        self.assertTrue(g.ticklog.left_session)
        self.assertTrue([t for t in self.logs(g) if t.startswith('SESSION_ENDED slot=p2 cause=left reason=1 ')])
        self.assertEqual([g.requests[i] for i in range(1, len(g.requests) + 1)], ['[X4LAN] LOBBY REQUEST LEAVE'])   # once
        end_tick()
        self.assertEqual(g.pauses, 1)
        self.assertEqual(g.drawn[1].name, 'You left the multiplayer session.')


MP_CHECK = 30


if __name__ == '__main__':
    unittest.main()
