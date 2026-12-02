-- Sync & network view (native_gate_sync_view, ON BY DEFAULT; docs/NETPLAY.md "Sync view"): PRESENTATION ONLY. Nothing
-- here is read by the simulation, the wire or the declared state; it reads the gate's counters and the relay's sync view
-- (gate.sync_view: the relay's NGSYNC once a second) and draws them.
--
-- What a player sees: Escape -> Multiplayer session has a "Sync & network" section (X4LAN_MP_UI.sync_rows, from
-- M.lines), and Ctrl+Shift+S toggles a small box at the top right of the HUD with the same lines in a fixed-width font:
--   IN SYNC  step 12 345 (compared 12 340)   or   OUT OF SYNC since step 12 001  (mismatches 3)
--   digests  1:3fa9c1d2  2:3fa9c1d2   (every client's short world digest of the compared step, from the relay)
--   game 06:51.2   steps/s 30.0 / 30   fps 58
--   window k 2  pilot 4   relay | direct | LAN (region)
--   players: slot, name in the slot's colour, ping
--   uptime 06:52   X4 Online 0.24.0 (gate 1a2b3c4d)
-- The box is off by default; native_gate_sync_view = {overlay = true} shows it from the start (showcase, streaming).
-- The verdict is the relay's: it compares every client's digest of every step. A relay of an older release sends no
-- sync view: "sync unknown (older relay)". Rows: SYNCVIEW_START, SYNCVIEW_SHOWN, SYNCVIEW_TOGGLE, SYNCVIEW_FRAME_ERROR.
X4LAN_SYNCVIEW = X4LAN_SYNCVIEW or {}
local M = X4LAN_SYNCVIEW

M.LAYER = 2                    -- over the menus (4..6) and the chat (3); a context menu (also 2) takes it while open
M.MENU_NAME = 'X4LanSyncView'
M.VIEW_TYPE = 'syncview'
M.FONT = 'Zekton bold fixed'   -- one width per character: digits stay in place from one frame to the next
M.FONTSIZE = 9
M.ROW_HEIGHT = 15
M.WIDTH = 430                  -- 1080p pixels (Helper.scaleX scales them with X4's UI scale)
M.MARGIN = 12
M.REFRESH_S = 0.25             -- the view's numbers are read again this often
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
    return 'SYNC UNKNOWN  (no sync view from this relay: an older relay)', 'text_lowlight'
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
  return 'IN SYNC  (every client the same at every compared step)', 'text_positive'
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
  local network = type(M.network) == 'function' and M.network() or nil
  if type(network) == 'table' then
    local modes = {direct = 'direct', relay = 'relay', lan = 'LAN'}
    view.mode = (modes[network.mode] or tostring(network.mode or 'relay')) .. (network.region and (' (' .. tostring(network.region) .. ')') or '')
  else
    view.mode = M.cfg.native_gate_relay_host and ('relay ' .. tostring(M.cfg.native_gate_relay_host)) or 'relay'
  end
  M.view = view
  return view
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

local function color(name)
  return type(Color) == 'table' and rawget(Color, name or 'text_normal') or nil
end

-- The text of overlay row i (a function cell: X4 reads it every frame).
function M.row_text(i)
  local row = M.rows and M.rows[i]
  if not row then
    return ''
  end
  return string.format('%-8s %s', row.label or '', row.text or '')
end

function M.row_color(i)
  local row = M.rows and M.rows[i]
  if row and row.slot then
    local c = palette(row.slot)
    if c then
      return {r = c.r, g = c.g, b = c.b, a = 100}
    end
  end
  return color(row and row.color or 'text_normal')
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
  local frame = Helper.createFrameHandle(m, {layer = M.LAYER, x = x, y = y, width = width, height = 10, standardButtons = {},
    startAnimation = false, blurBackground = false, playerControls = true, useMiniWidgetSystem = true, keepHUDVisible = true,
    keepCrosshairVisible = true, enableDefaultInteractions = false, closeOnUnhandledClick = false, viewHelperType = M.VIEW_TYPE})
  frame:setBackground('solid', {color = color('optionsmenu_cell_background') or nil})
  local fontsize = (type(Helper) == 'table' and type(Helper.scaleFont) == 'function') and Helper.scaleFont(M.FONT, M.FONTSIZE)
    or M.FONTSIZE
  local lines = frame:addTable(1, {tabOrder = 0, x = 4, y = 2, width = width - 8, highlightMode = 'off', reserveScrollBar = false,
    borderEnabled = false})
  for i = 1, M.ROWS do
    local row = lines:addRow(false, {})
    row[1]:createText(function() return M.row_text(i) end, {font = M.FONT, fontsize = fontsize, minRowHeight = M.ROW_HEIGHT,
      color = function() return M.row_color(i) end})
  end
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
  if layer_owner() == 'other' then
    return false
  end
  if (M.failures or 0) >= 3 and (M.frames or 0) < (M.retry_at or 0) then
    return false
  end
  local ok, why = pcall(build)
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
  M.shows = (M.shows or 0) + 1
  if M.shows <= 5 or M.shows % 100 == 0 then
    log('SYNCVIEW_SHOWN count=' .. M.shows)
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

local function in_game()
  if type(M.in_game) == 'function' then
    return M.in_game()
  end
  local ok, menu_up = pcall(function()   -- not over X4's start menu (before the load, after the end)
    local ffi = require('ffi')
    pcall(ffi.cdef, 'bool IsStartmenu(void);')
    return ffi.C.IsStartmenu()
  end)
  return not ok or menu_up == false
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
