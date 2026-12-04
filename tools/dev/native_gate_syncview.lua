-- Sync & network view (native_gate_sync_view, ON BY DEFAULT; docs/NETPLAY.md "Sync view"): PRESENTATION ONLY. Nothing
-- here is read by the simulation, the wire or the declared state; it reads the gate's counters and the relay's sync view
-- (gate.sync_view: the relay's NGSYNC once a second) and draws them.
--
-- What a player sees: Escape -> Multiplayer session has a "Sync & network" section (X4LAN_MP_UI.sync_rows, from
-- M.lines), and Ctrl+Shift+S toggles a small box at the top right of the HUD with the same lines in a fixed-width font:
--   IN SYNC  step 12 345 (compared 12 340)   or   OUT OF SYNC since step 12 001  (mismatches 3)
--   digests  1:3fa9c1d2  2:3fa9c1d2   (every client's short world digest of the compared step, from the relay)
--   game 06:51.2   steps/s 30.0 / 30   fps 58
--   window k 2  pilot 4   relay | direct | LAN (region)   (the connection's kind, never an address: M.mode_text)
--   players: slot, name in the slot's colour, ping
--   uptime 06:52   X4 Online 0.24.0 (gate 1a2b3c4d)
-- The box is off by default; native_gate_sync_view = {overlay = true} shows it from the start (showcase, streaming).
-- The verdict is the relay's: it compares every client's digest of every step. A relay of an older release sends no
-- sync view: "sync unknown (older relay)". Rows: SYNCVIEW_START, SYNCVIEW_SHOWN, SYNCVIEW_TOGGLE, SYNCVIEW_FRAME_ERROR,
-- SYNCVIEW_STATUS (once a minute: frames, fps, the FFI's ctype table (M.ffi_lib), who holds the box's layer),
-- SYNCVIEW_YIELD (a menu needs the box's frame), SYNCVIEW_OUT (once: the relay's first differing step, M.note_out).
X4LAN_SYNCVIEW = X4LAN_SYNCVIEW or {}
local M = X4LAN_SYNCVIEW

-- Layer 1, X4's help text layer (ego_helptext, HelpTextMenu): over the top bar and the context menus (2), the chat (3)
-- and the menus (4..6). A help text takes the layer while it shows; the box gives way and comes back after. Not layer 2
-- (0.24.1): X4's TopLevelMenu, the HUD's top bar, holds layer 2 in every flight (menu_toplevel.lua config.layer = 2), so
-- that box was shown at the load and gone for good at the first frame of the top bar (live 2 Dec: shows=1, never again).
M.LAYER = 1
M.MENU_NAME = 'X4LanSyncView'
M.VIEW_TYPE = 'syncview'
M.FONT = 'Zekton bold fixed'   -- one width per character: digits stay in place from one frame to the next
M.FONTSIZE = 9
M.ROW_HEIGHT = 15
M.WIDTH = 430                  -- 1080p pixels (Helper.scaleX scales them with X4's UI scale)
M.MARGIN = 12
M.REFRESH_S = 0.25             -- the view's numbers are read again this often
M.STATUS_S = 60                -- a SYNCVIEW_STATUS row this often (real seconds)
M.STALE_S = 5                  -- a sync view older than this: "no word from the relay"
M.VK_SHIFT, M.VK_CONTROL, M.VK_S = 0x10, 0x11, 0x53

local function log(text)
  if type(DebugError) == 'function' then
    DebugError('[X4LAN] ' .. tostring(text))
  end
end

function M.now()
  if type(getElapsedTime) == 'function' then
    local ok, t = pcall(getElapsedTime)
    if ok and type(t) == 'number' then
      return t
    end
  end
  return 0
end

-- 12345 -> '12 345' (digits in groups: easy to read in a video).
function M.grouped(n)
  n = tonumber(n)
  if not n then
    return '-'
  end
  local text = tostring(math.floor(n))
  local out = text:reverse():gsub('(%d%d%d)', '%1 '):reverse()
  return (out:gsub('^ ', ''))
end

function M.clock(seconds, tenths)
  seconds = tonumber(seconds)
  if not seconds or seconds < 0 then
    return '--:--'
  end
  local h = math.floor(seconds / 3600)
  local m = math.floor(seconds / 60) % 60
  local s = seconds % 60
  local text = tenths and string.format('%02d:%04.1f', m, s) or string.format('%02d:%02d', m, math.floor(s))
  return h > 0 and (string.format('%d:', h) .. text) or text
end

local function pairs_of(text)
  local out = {}
  for slot, value in tostring(text or ''):gmatch('(%d+):([%w]+)') do
    out[tonumber(slot)] = value
  end
  return out
end

-- gate.sync_view()'s text ("age_ms=.. count=.. refused=.. view=<NGSYNC fields>") as a table, nil without one.
function M.parse(text)
  if type(text) ~= 'string' then
    return nil
  end
  local age = tonumber(text:match('age_ms=(%d+)'))
  local view = text:match('view=(.*)$')
  if not age or not view then
    return nil
  end
  local f = {}
  for field in (view .. '|'):gmatch('([^|]*)|') do
    f[#f + 1] = field
  end
  if #f < 8 then
    return nil
  end
  local rtt = {}
  for slot, ms in pairs(pairs_of(f[6])) do
    rtt[slot] = tonumber(ms)
  end
  return {age = age / 1000, count = tonumber(text:match('count=(%d+)')), compared = tonumber(f[1]),
    mismatches = tonumber(f[2]) or 0, first = tonumber(f[3]), diverged = f[4] == '1', digests = pairs_of(f[5]), rtt = rtt,
    k = tonumber(f[7]), pilot = tonumber(f[8])}
end

-- The verdict line: (text, colour name).
function M.verdict(view)
  local sync = view.sync
  if not sync then
    return 'SYNC UNKNOWN  (an older relay: no sync view)', 'text_lowlight'
  end
  if sync.age > M.STALE_S then
    return string.format('SYNC: no word from the relay for %d s', math.floor(sync.age)), 'text_warning'
  end
  if sync.diverged then
    return string.format('OUT OF SYNC  since step %s  (mismatches %d)', M.grouped(sync.first), sync.mismatches), 'text_error'
  end
  if sync.mismatches > 0 then
    return string.format('IN SYNC again  (mismatches %d, first at step %s)', sync.mismatches, M.grouped(sync.first)),
      'text_warning'
  end
  return 'IN SYNC  (every compared step equal)', 'text_positive'
end

local function palette(slot)
  local core = X4LAN_UI_REPLAY_CORE
  local colours = type(core) == 'table' and core.PLAYER_PALETTE or nil
  local c = type(colours) == 'table' and colours[slot] or nil
  return type(c) == 'table' and c or nil
end

-- The lines of the view (the session page's section and the overlay): {label, text, color, slot}.
function M.lines(view)
  local out = {}
  local text, color = M.verdict(view)
  out[#out + 1] = {label = 'Sync', text = text, color = color}
  local sync = view.sync
  out[#out + 1] = {label = 'Step', text = M.grouped(view.step) .. (sync and sync.compared and
    ('   compared ' .. M.grouped(sync.compared)) or '') .. '   game ' .. M.clock(view.game, true)}
  if sync and next(sync.digests) then
    local parts = {}
    for slot = 1, 8 do
      if sync.digests[slot] then
        parts[#parts + 1] = slot .. ':' .. sync.digests[slot]
      end
    end
    local own = sync.digests[view.slot]
    out[#out + 1] = {label = 'Digests', text = table.concat(parts, '  '),
      color = sync.diverged and 'text_error' or 'text_normal'}
    out[#out + 1] = {label = 'This PC', text = 'player ' .. tostring(view.slot) .. '  digest ' .. tostring(own or '-')}
  end
  out[#out + 1] = {label = 'Speed', text = string.format('steps/s %4.1f / %d   fps %d', view.sps or 0, view.target or 0,
    math.floor((view.fps or 0) + 0.5))}
  local window = {}
  local k = sync and sync.k or view.k
  local pilot = sync and sync.pilot or view.pilot
  if k then
    window[#window + 1] = 'window k ' .. k
  end
  if pilot then
    window[#window + 1] = 'input delay ' .. pilot .. ' steps'
  end
  window[#window + 1] = view.mode or 'relay'
  out[#out + 1] = {label = 'Network', text = table.concat(window, '   ')}
  for slot = 1, tonumber(view.clients) or 0 do
    local name = type(view.names) == 'table' and view.names[slot] or ('Player ' .. slot)
    local ms = sync and sync.rtt[slot]
    out[#out + 1] = {label = slot == 1 and 'Players' or '', slot = slot,
      text = string.format('%d %-16s %s', slot, tostring(name):sub(1, 16), ms and (ms .. ' ms') or '')}
  end
  out[#out + 1] = {label = 'Session', text = 'uptime ' .. M.clock(view.uptime) .. '   ' .. tostring(view.release or '')}
  return out
end

-- ---- the view's numbers (M.read) ----------------------------------------------------------------------------------
local function status()
  local g = M.gate
  if g and type(g.poll) == 'function' then
    local ok, s = pcall(g.poll)
    if ok and type(s) == 'table' then
      return s
    end
  end
  return {}
end

local function game_time()
  if type(GetCurTime) == 'function' then
    local ok, t = pcall(GetCurTime)
    if ok and type(t) == 'number' then
      return t
    end
  end
  return nil
end

-- The relay's first differing step, once per value: the row SYNCVIEW_OUT first=<step> compared=<step> mismatches=<n>
-- diverged=<true|false> digests=<slot:hex,...>. The launcher reads it in this client's log (session.monitor_play's
-- client_hook, netplay.Flow.client_line) and makes the automatic desync report on every player's PC within seconds of
-- the split, a joiner's too (docs/NETPLAY.md "Problem reports"). A log row only: nothing else reads it.
function M.note_out(sync)
  if type(sync) ~= 'table' or type(sync.first) ~= 'number' or M.out_first == sync.first then
    return
  end
  M.out_first = sync.first
  local digests = {}
  for slot, hex in pairs(sync.digests or {}) do
    digests[#digests + 1] = tostring(slot) .. ':' .. tostring(hex)
  end
  table.sort(digests)
  log(string.format('SYNCVIEW_OUT first=%d compared=%s mismatches=%d diverged=%s digests=%s', sync.first,
    tostring(sync.compared or '-'), tonumber(sync.mismatches) or 0, tostring(sync.diverged == true),
    #digests > 0 and table.concat(digests, ',') or '-'))
end

function M.read()
  local t = M.now()
  local s = status()
  local step = tonumber(s.issued) or tonumber(s.completed) or 0
  local text
  if M.gate and type(M.gate.sync_view) == 'function' then
    local ok, v = pcall(M.gate.sync_view)
    text = ok and v or nil
  end
  local view = M.view or {}
  if M.rate_at and t > M.rate_at then
    view.sps = (step - (M.rate_step or step)) / (t - M.rate_at)
    view.fps = (M.frames - (M.rate_frames or M.frames)) / (t - M.rate_at)
  end
  if not M.rate_at or t - M.rate_at >= 1 then
    M.rate_at, M.rate_step, M.rate_frames = t, step, M.frames
  end
  view.sync = M.parse(text)
  M.note_out(view.sync)
  view.step, view.game, view.slot, view.clients = step, game_time(), M.slot, M.clients
  view.target = tonumber(M.cfg.native_gate_tick_hz) or 60
  view.uptime = t - (M.started_at or t)
  view.release = M.release
  local names = {}
  local chat = X4LAN_CHAT
  for slot = 1, tonumber(M.clients) or 0 do
    local ok, name = false, nil
    if type(chat) == 'table' and type(chat.section) == 'table' and type(chat.section.name_of) == 'function' then
      ok, name = pcall(chat.section.name_of, slot)
    end
    names[slot] = ok and type(name) == 'string' and name or ('Player ' .. slot)
  end
  view.names = names
  local okn, network = false, nil
  if type(M.network) == 'function' then
    okn, network = pcall(M.network)
  end
  view.mode = M.mode_text(okn and network or nil)
  M.view = view
  return view
end

-- The connection in words, NEVER an address (0.25.1 showed the relay's IP here, so a stream of the box or the page showed
-- the host's address): relay / direct / LAN from the lobby's state (M.network, the probe's), and the relay site's region
-- when it is a plain name. Without a lobby's state (a test rig): 'relay'. The address is on the session page only, behind
-- its own "Show" that is off by default (native_gate_lobby.lua UI.sync_rows, M.address), never in M.lines.
M.MODES = {direct = 'direct', relay = 'relay', lan = 'LAN'}
function M.mode_text(network)
  if type(network) ~= 'table' then
    return 'relay'
  end
  local text = M.MODES[network.mode] or 'relay'
  local region = type(network.region) == 'string' and network.region or nil
  -- a region is a short name ('eu', 'us-east'); anything with a digit run, a dot or a colon could be an address
  if region and #region <= 24 and region:match('^%a[%w _%-]*$') and not region:find('%d%d') then
    text = text .. ' (' .. region .. ')'
  end
  return text
end

-- The relay's address as this PC sends to it (HOST:PORT), for the session page's "Show" only (support); nil without one.
function M.address()
  local cfg = M.cfg or {}
  local host = cfg.native_gate_relay_host or cfg.host
  if host == nil then
    return nil
  end
  return tostring(host) .. ':' .. tostring(cfg.port or '?')
end

-- ---- the overlay --------------------------------------------------------------------------------------------------
local function menu()
  if M.menu then
    return M.menu
  end
  local m = {name = M.MENU_NAME, frames = {}}
  if type(Helper) == 'table' and type(Helper.registerMenu) == 'function' then
    Helper.registerMenu(m)
  end
  m.frames = m.frames or {}
  function m.viewCreated(layer, ...) end
  function m.onCloseElement(why, layer)
    if layer ~= nil and layer ~= M.LAYER then
      return
    end
    M.shown, M.frame = nil, nil
  end
  function m.cleanup() end
  M.menu = m
  return m
end

local function layer_owner()
  if type(View) ~= 'table' or type(View.menus) ~= 'table' then
    return 'unknown'
  end
  for _, v in ipairs(View.menus) do
    if v.id == 'Helper' .. M.LAYER then
      return v.name == M.MENU_NAME and 'ours' or 'other'
    end
  end
  return 'none'
end

-- 'ours', 'other:<menu>' or 'none', and the view's frames (X4 holds View.maxFrames, 5): the SYNCVIEW_STATUS row's.
local function layer_text()
  if type(View) ~= 'table' or type(View.menus) ~= 'table' then
    return 'unknown'
  end
  local frames = (View.currentFrames and View.maxFrames) and (' view=' .. View.currentFrames .. '/' .. View.maxFrames) or ''
  for _, v in ipairs(View.menus) do
    if v.id == 'Helper' .. M.LAYER then
      return (v.name == M.MENU_NAME and 'ours' or ('other:' .. tostring(v.name))) .. frames
    end
  end
  return 'none' .. frames
end

-- X4's view holds at most View.maxFrames (5) frames: the box takes one only while there is room, and a menu that needs
-- them all (a 4-frame menu beside the top bar) is not refused because of it: its registration hides the box first (it
-- comes back once there is room), as the chat does (native_gate_chat.lua watch_view).
local function room()
  if type(View) ~= 'table' or not View.currentFrames or not View.maxFrames then
    return true
  end
  return layer_owner() == 'ours' or View.currentFrames + 1 <= View.maxFrames
end

function M.watch_view()
  if M.view_watched or type(View) ~= 'table' or type(View.registerMenu) ~= 'function' then
    return
  end
  M.view_watched = true
  local stock = View.registerMenu
  View.registerMenu = function(id, kind, callback, clear, descriptors, name, properties)
    if id ~= 'Helper' .. M.LAYER and M.shown and View.currentFrames and View.maxFrames and layer_owner() == 'ours' then
      local n, replaced = 0, 0
      for _ in pairs(descriptors or {}) do
        n = n + 1
      end
      for _, v in ipairs(View.menus or {}) do
        if v.id == id then
          replaced = v.numframes or 0
        end
      end
      if n + View.currentFrames - replaced > View.maxFrames then
        log('SYNCVIEW_YIELD view=' .. tostring(id) .. ' frames=' .. n)
        M.hide()
      end
    end
    return stock(id, kind, callback, clear, descriptors, name, properties)
  end
end

local function color(name)
  return type(Color) == 'table' and rawget(Color, name or 'text_normal') or nil
end

-- The text of overlay row i (a function cell: X4 reads it every frame).
function M.row_text(i)
  local row = M.rows and M.rows[i]
  if not row then
    return ''
  end
  local text = string.format('%-8s %s', row.label or '', row.text or '')
  return M.cols and #text > M.cols and text:sub(1, M.cols) or text   -- the box's width in characters (build)
end

-- What the box shows now (every row's text and colour name): a change updates the frame.
function M.signature()
  local parts = {}
  for i = 1, M.ROWS do
    local row = M.rows and M.rows[i]
    parts[i] = M.row_text(i) .. '|' .. tostring(row and (row.slot or row.color) or '')
  end
  return table.concat(parts, '\n')
end

function M.row_color(i)
  local row = M.rows and M.rows[i]
  if row and row.slot then
    local c = palette(row.slot)
    if c then
      return {r = c.r, g = c.g, b = c.b, a = 100}
    end
  end
  return color(row and row.color or 'text_normal') or color('text_normal') or {r = 255, g = 255, b = 255, a = 100}
end

M.ROWS = 14   -- rows of the box (the lines of 8 players fit)

local function scaled(value)
  return (type(Helper) == 'table' and type(Helper.scaleX) == 'function') and Helper.scaleX(value) or value
end

local function build()
  local m = menu()
  local width = math.floor(scaled(M.WIDTH))
  local x = math.floor((Helper.viewWidth or 1920) - width - scaled(M.MARGIN))
  local y = math.floor(scaled(M.MARGIN))
  if m.frames and m.frames[M.LAYER] then
    Helper.clearDataForRefresh(m, M.LAYER)
  end
  -- As tall as the view first: X4's table:getVisibleHeight() is capped by the frame's available height, so 0.24.1's
  -- frame of height 10 measured its table at ~6 px and drew a dark strip without lines (live 2 Dec). Then as tall as
  -- its table (below), as the chat does.
  local tall = math.max(100, math.floor((Helper.viewHeight or 1080) - y))
  local frame = Helper.createFrameHandle(m, {layer = M.LAYER, x = x, y = y, width = width, height = tall, standardButtons = {},
    startAnimation = false, blurBackground = false, playerControls = true, useMiniWidgetSystem = true, keepHUDVisible = true,
    keepCrosshairVisible = true, enableDefaultInteractions = false, closeOnUnhandledClick = false, viewHelperType = M.VIEW_TYPE})
  frame:setBackground('solid', {color = color('optionsmenu_cell_background') or nil})
  -- The font size as the chat gives it: unscaled (X4's text cell scales it with the UI); measured scaled. A row is cut
  -- at the box's width (M.cols characters of the fixed-width font), so a long verdict never runs past the box.
  local drawn = (type(Helper) == 'table' and type(Helper.scaleFont) == 'function') and Helper.scaleFont(M.FONT, M.FONTSIZE)
    or M.FONTSIZE
  local f = M.ffi_lib()
  local okw, ten = false, nil
  if f then
    okw, ten = pcall(function() return f.C.GetTextWidth('0000000000', M.FONT, drawn) end)
  end
  local char = okw and type(ten) == 'number' and ten > 0 and ten / 10 or 0.6 * drawn
  M.cols = math.max(20, math.floor((width - 8 - 2 * ((type(Helper) == 'table' and Helper.standardTextOffsetx) or 5)) / char))
  local lines = frame:addTable(1, {tabOrder = 0, x = 4, y = 2, width = width - 8, highlightMode = 'off', reserveScrollBar = false,
    borderEnabled = false})
  for i = 1, M.ROWS do
    local row = lines:addRow(false, {})
    row[1]:createText(function() return M.row_text(i) end, {font = M.FONT, fontsize = M.FONTSIZE, minRowHeight = M.ROW_HEIGHT,
      color = function() return M.row_color(i) end})
  end
  M.geometry = string.format('x=%d y=%d w=%d view=%sx%s ui=%s cols=%d', x, y, width, tostring(Helper.viewWidth),
    tostring(Helper.viewHeight), tostring(Helper.uiScale), M.cols)
  frame.properties.height = lines:getVisibleHeight() + 4
  local minimized = Helper.minimizedMenu   -- frame:display() closes a minimized menu: the overlay must not do that
  Helper.minimizedMenu = nil
  local ok, why = pcall(frame.display, frame)
  Helper.minimizedMenu = minimized
  if not ok then
    error(why, 0)
  end
  M.frame = frame
end

function M.display()
  M.watch_view()
  if layer_owner() == 'other' or not room() then   -- another menu's frame on our layer, or a full view
    return false
  end
  if (M.failures or 0) >= 3 and (M.frames or 0) < (M.retry_at or 0) then
    return false
  end
  local ok, why = pcall(build)
  if ok and layer_owner() == 'none' then   -- X4's view helper refused the frame: not shown, so not built again every frame
    ok, why = false, 'the view helper did not take the frame'
  end
  if not ok then
    M.failures = (M.failures or 0) + 1
    if M.failures >= 3 then
      M.retry_at = (M.frames or 0) + 600
    end
    log('SYNCVIEW_FRAME_ERROR ' .. tostring(why))
    M.shown, M.frame = nil, nil
    return false
  end
  M.failures = 0
  M.shown = true
  M.sig = M.signature()
  M.shows = (M.shows or 0) + 1
  if M.shows <= 5 or M.shows % 100 == 0 then
    log('SYNCVIEW_SHOWN count=' .. M.shows .. ' ' .. tostring(M.geometry))
  end
  return true
end

function M.hide()
  if M.shown and M.menu and layer_owner() == 'ours' and type(Helper) == 'table' then
    pcall(Helper.clearFrame, M.menu, M.LAYER)
  end
  M.shown, M.frame = nil, nil
end

function M.toggle(by)
  M.on = not M.on
  log('SYNCVIEW_TOGGLE on=' .. tostring(M.on) .. ' by=' .. tostring(by or 'key'))
  if not M.on then
    M.hide()
  end
end

-- Ctrl+Shift+S (the gate's gate.ui_key: X4's UI Lua reaches no user32): a press toggles the box once.
local function down(vk)
  if M.keys then
    return M.keys(vk)
  end
  local g = M.gate
  if g and type(g.ui_key) == 'function' then
    local ok, s = pcall(g.ui_key, vk)   -- GetAsyncKeyState's word: the top bit while the key is down
    return ok and type(s) == 'number' and (s < 0 or (s % 65536) >= 32768) or false
  end
  return false
end

function M.poll_key()
  local pressed = down(M.VK_CONTROL) and down(M.VK_SHIFT) and down(M.VK_S)
  if pressed and not M.held then
    M.toggle('key')
  end
  M.held = pressed
end

-- LuaJIT's FFI: require('ffi') and its declaration ONCE, never in a frame. Until 2 Dec in_game did both in every frame
-- while the box was on, and X4 9.00 does not survive that (live, 2 Dec, start menu at 120 frames a second):
--   * require('ffi') again and again: X4 exits with a stack overflow (0xC00000FD) after about 8,000 of them (one a
--     frame: 7,100..8,300; 100 a frame: 8,000..8,500), a minute over the start menu, a few minutes in a session
--     (showcase take dz_svtest4 and the diagnostic variants: per-frame require alone crashes; per-frame cdef alone not);
--   * ffi.cdef of a function takes a new entry of LuaJIT's ctype table every time, even for a declaration made before
--     (1 for 'bool IsStartmenu(void);'), and that table has 65,536 for the whole UI state, X4's own menus included:
--     full after ~54,000 frames ("table overflow" for every new FFI type from then on, X4's own menus' too).
-- M.ffi: tests put a stand-in here; M.declared: the declaration is made.
function M.ffi_lib()
  if M.ffi == nil then
    local ok, f = pcall(require, 'ffi')
    M.ffi = ok and type(f) == 'table' and f or false
  end
  if M.ffi and not M.declared then
    M.declared = true
    pcall(M.ffi.cdef, 'bool IsStartmenu(void);')   -- already declared by the probe or X4's own menus: that one stays
    pcall(M.ffi.cdef, 'float GetTextWidth(const char*const text, const char*const fontname, const float fontsize);')
  end
  return M.ffi or nil
end

local function in_game()
  if type(M.in_game) == 'function' then
    return M.in_game()
  end
  local f = M.ffi_lib()   -- not over X4's start menu (before the load, after the end)
  if not f then
    return true
  end
  local ok, menu_up = pcall(function() return f.C.IsStartmenu() end)
  return not ok or menu_up == false
end

-- The fill of LuaJIT's ctype table (see M.ffi_lib): an anonymous struct's ctype names its own entry, the newest, so
-- 'ctype<struct 812>' says 812 entries are taken (it takes 2 more). nil without the FFI. For the SYNCVIEW_STATUS row:
-- a number that climbs from one row to the next is a declaration made again and again somewhere.
function M.ctypes()
  local f = M.ffi_lib()
  if not f or type(f.typeof) ~= 'function' then
    return nil
  end
  local ok, t = pcall(f.typeof, 'struct { int x4lan_probe; }')
  return ok and tonumber(tostring(t):match('struct (%d+)')) or nil
end

function M.update()
  if not M.started then
    return
  end
  M.frames = (M.frames or 0) + 1
  M.poll_key()
  local t = M.now()
  if not M.read_at or t - M.read_at >= M.REFRESH_S then
    M.read_at = t
    pcall(M.read)
    if M.view then
      M.rows = M.lines(M.view)
    end
    -- X4 reads a function cell when its frame is updated, not by itself: the shown box is updated whenever its lines
    -- changed (0.24.1 never did: its box kept the numbers of its first frame, live 2 Dec), as the chat does.
    if M.shown and M.frame then
      local sig = M.signature()
      if sig ~= M.sig then
        M.sig = sig
        local ok, why = pcall(M.frame.update, M.frame)
        if not ok then
          log('SYNCVIEW_FRAME_ERROR update ' .. tostring(why))
          M.hide()
        end
      end
    end
  end
  local want = M.on and in_game()
  local owner = layer_owner()
  if M.shown and (owner == 'none' or owner == 'other') then
    M.shown, M.frame = nil, nil   -- cleared by X4 or taken by a context menu: shown again once the layer is free
  end
  if want and not M.shown then
    M.display()
  elseif not want and M.shown then
    M.hide()
  end
  if not M.status_at or (tonumber(t) or 0) - M.status_at >= M.STATUS_S then
    M.status()
  end
end

-- SYNCVIEW_STATUS once a minute (and at the start): the frames this file has seen, their rate since the last row, the
-- fill of LuaJIT's ctype table (M.ctypes: steady from one row to the next) and the box's state.
function M.status()
  local t = tonumber(M.now()) or 0
  local fps = M.status_at and t > M.status_at and (M.frames - (M.status_frames or 0)) / (t - M.status_at) or nil
  M.status_at, M.status_frames = t, M.frames
  log(string.format('SYNCVIEW_STATUS frames=%d fps=%s ctypes=%s on=%s shown=%s shows=%d layer=%d:%s', M.frames,
    fps and string.format('%.0f', fps) or '-', tostring(M.ctypes() or '-'), tostring(M.on == true),
    tostring(M.shown == true), M.shows or 0, M.LAYER, layer_text()))
end

-- o: {cfg, gate, slot, clients, release, network = function() -> the lobby state's network}
function M.start(o)
  M.cfg, M.gate, M.slot, M.clients = o.cfg or {}, o.gate, o.slot, o.clients
  local spec = type(M.cfg.native_gate_sync_view) == 'table' and M.cfg.native_gate_sync_view or {}
  M.on = spec.overlay == true
  M.network = o.network
  M.release = o.release
  M.frames, M.started_at, M.started = 0, M.now(), true
  log('SYNCVIEW_START overlay=' .. tostring(M.on) .. ' key=Ctrl+Shift+S sync_view=' ..
    tostring(o.gate ~= nil and type(o.gate.sync_view) == 'function'))
  return M
end

return M
