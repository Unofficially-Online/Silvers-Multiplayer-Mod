-- The feature matrix's aim (tools/dev/feature_matrix.py rig_patch copies this file into the tree under test as
-- tools/dev/native_gate_bot_zz_fm_aim.lua: the mission bot's file list loads it after native_gate_bot_suit_seat.lua).
-- TEST RIG ONLY, never part of a player's game. A closing search on what X4's crosshair names, by the walking look axes
-- (FP_YAW / FP_PITCH pulses: about FMA.RATE_YAW / FMA.RATE_PITCH rad a pulse at 1.0, K.UI_YAW_RATE / K.UI_PITCH_RATE),
-- in place of the seat look's key steps (about 0.23 rad: the chair's narrow box fell between two of them in about one
-- look of two, gate rc1 13 Dec) and of the talk's pitch-only sweep after the facing (the facing stopped 0.16 rad off
-- after 8 turns and 40 fines on rc1 / tip, and the sweep never crossed the person).
--   The search: a raster of segments (n pulses on one axis), the crosshair read every tick. At the first hit the pulses
-- stop and the view settles; still on the target: 'aimed'. Lost (the view ran on past a narrow box): back the other way
-- at half the value, one pulse at a time with a read after each (closing: half again at each pass, FMA.CLOSES passes),
-- then on with the raster. The raster's end or the tick cap: 'aim_failed' (the report marks the cell RIG: the rig did
-- not aim, so nothing is known of the feature). Pure Lua (tests/test_fm_rig_aim.py drives it with a simulated view).
local FMA = {}
FMA.YAW, FMA.PITCH = 0xd, 0xe              -- FP_YAW, FP_PITCH (walking axes; FP_PITCH above 0 looks down)
FMA.RATE_YAW, FMA.RATE_PITCH = 0.016, 0.014
FMA.PERIOD = 2                             -- ticks from one pulse to the next (set, then 0 the next tick)
FMA.SETTLE = 6                             -- ticks the view takes to settle before a hit counts
FMA.CLOSES = 4                             -- closing passes after a hit was lost (values 0.5, 0.25, 0.125, 0.125)
FMA.BACK = 12                              -- pulses of one closing pass at most
FMA.LOSSES = 4                             -- hits lost for good before the search gives up ('unstable')
FMA.FLOOR = 0.125                          -- the smallest pulse value (about 0.002 rad of yaw)

local function wrap(x) return (x + math.pi) % (2 * math.pi) - math.pi end

-- A raster: rows of yaw sweeps `width` rad either side of the start (`full`: one whole turn per row, every row the same way), the first
-- sweep toward `side` (+1 / -1), rows `row_step` rad of pitch apart (pitch offsets in `rows`, 0 = the start's).
function FMA.raster(o)
  local segs, side = {}, (o.side or 1) >= 0 and 1 or -1
  local yaw_n = math.floor((o.width or 0.45) / FMA.RATE_YAW + 0.5)
  local full_n = math.floor(2 * math.pi / FMA.RATE_YAW * 1.04 + 0.5)
  local pitch_at = 0
  for i, row in ipairs(o.rows or {0}) do
    local dp = math.floor((row - pitch_at) / FMA.RATE_PITCH + 0.5)
    if dp ~= 0 then
      segs[#segs + 1] = {axis = FMA.PITCH, sign = dp > 0 and 1 or -1, pulses = math.abs(dp), value = 1}
      pitch_at = pitch_at + dp * FMA.RATE_PITCH
    end
    if o.full then
      segs[#segs + 1] = {axis = FMA.YAW, sign = side, pulses = full_n, value = 1}
    elseif i == 1 then
      segs[#segs + 1] = {axis = FMA.YAW, sign = side, pulses = yaw_n, value = 1}
      segs[#segs + 1] = {axis = FMA.YAW, sign = -side, pulses = 2 * yaw_n, value = 1}
      side = -side
    else
      side = -side
      segs[#segs + 1] = {axis = FMA.YAW, sign = side, pulses = 2 * yaw_n, value = 1}
    end
    -- (whole turns keep their way: in a ship one pulse turned the facing only ~0.0018 rad, rc1 13 Dec 07:10, so a
    -- 'whole' turn covered ~0.75 rad and a turn back would only look again where the last one looked)
  end
  return segs
end

-- io: read() -> hit (bool), text (what the crosshair names, or nil); axis(axis, value); facing() -> yaw or nil
-- (optional, only measured). o: limit (ticks), period, settle.
function FMA.search(io, segs, o)
  o = o or {}
  local PERIOD, SETTLE, LIMIT = o.period or FMA.PERIOD, o.settle or FMA.SETTLE, o.limit or 2400
  local S = {done = false, result = nil, why = nil, ticks = 0, pulses = 0, yaw_pulses = 0, closes = 0, losses = 0,
    seg = 1, sent = 0, phase = 'settle', wait = SETTLE, after = 'scan', on = nil, since = PERIOD, hit_text = nil}
  local ok_f, f0 = pcall(function() return io.facing and io.facing() end)
  S.facing0 = ok_f and f0 or nil
  local function off()
    if S.on then io.axis(S.on, 0); S.on = nil end
  end
  local function fire(axis, value)
    io.axis(axis, value)
    S.on, S.since, S.pulses = axis, 0, S.pulses + 1
    if axis == FMA.YAW then S.yaw_pulses = S.yaw_pulses + value end
  end
  local function moved()
    local ok, f = pcall(function() return io.facing and io.facing() end)
    if ok and f and S.facing0 then return wrap(f - S.facing0) end
    return nil
  end
  local function summary()
    local m = moved()
    local rate = m and math.abs(S.yaw_pulses) >= 10 and math.abs(m) / math.abs(S.yaw_pulses) or nil   -- net yaw / net pulses
    return string.format('ticks=%d pulses=%d closes=%d losses=%d yaw_moved=%s rate=%s', S.ticks, S.pulses, S.closes,
      S.losses, m and string.format('%.3f', m) or '-', rate and string.format('%.4f', rate) or '-')
  end
  local function finish(result, why)
    off()
    S.done, S.result, S.why = true, result, why
    return 'fm_aim ' .. result .. (why and (' why=' .. why) or '') .. ' ' .. summary() ..
      (S.hit_text and (' at=' .. S.hit_text) or '')
  end
  function S.release() off() end
  function S.summary() return summary() end

  -- the last segment that moved: the closing goes back along it
  local function back_axis() return S.last_axis or FMA.YAW end

  function S.step()
    if S.done then return nil end
    S.ticks = S.ticks + 1
    S.since = S.since + 1
    if S.on then off() end                  -- a pulse is one tick long
    if S.ticks > LIMIT then return finish('aim_failed', 'limit') end
    local hit, text = io.read()
    if S.phase == 'settle' then
      S.wait = S.wait - 1
      if S.wait > 0 then return nil end
      if hit then
        S.hit_text = text
        return finish('aimed')
      end
      if S.after == 'close' then
        -- lost while settling: back the other way at half the value
        S.losses = S.losses + 1
        if S.losses > FMA.LOSSES then return finish('aim_failed', 'unstable') end
        -- lost again during a closing pass: the next pass is finer still
        S.close_value = S.from == 'close' and math.max(FMA.FLOOR, S.close_value / 2) or 0.5
        S.closes, S.close_sign, S.close_left = 1, -S.last_sign, FMA.BACK
        S.phase = 'close'
        return nil
      end
      S.phase = 'scan'
      return nil
    end
    if hit then
      -- a hit while moving: the pulses stop, the view settles, then it must still be on the target
      S.hit_text = text
      S.from = S.phase
      S.phase, S.wait, S.after = 'settle', SETTLE, 'close'
      return 'fm_aim seen ' .. tostring(text) .. ' ' .. summary()
    end
    if S.since < PERIOD then return nil end
    if S.phase == 'close' then
      if S.close_left <= 0 then
        if S.closes >= FMA.CLOSES then
          S.phase = 'scan'                  -- on with the raster where it was
          return nil
        end
        S.closes = S.closes + 1
        S.close_sign = -S.close_sign
        S.close_value = math.max(FMA.FLOOR, S.close_value / 2)
        S.close_left = FMA.BACK
      end
      S.close_left = S.close_left - 1
      S.last_sign = S.close_sign
      fire(back_axis(), S.close_sign * S.close_value)
      return nil
    end
    -- the scan: the next pulse of the raster
    local seg = segs[S.seg]
    while seg and S.sent >= seg.pulses do
      S.seg, S.sent = S.seg + 1, 0
      seg = segs[S.seg]
    end
    if not seg then return finish('aim_failed', 'raster_end') end
    S.sent = S.sent + 1
    S.last_axis, S.last_sign = seg.axis, seg.sign
    fire(seg.axis, seg.sign * seg.value)
    return nil
  end
  return S
end

X4LAN_FM_AIM = FMA

local ok_ffi, ffi = pcall(require, 'ffi')

-- The seat: M.suit_seat_look with one turn of its key steps, then the closing search on the seat (a whole turn of the
-- yaw axis at the start's pitch, then one a little lower). Already seated (tools.foot_where's occupied=): 'seated' at
-- once. Aim only (the rig's op fm_aim, M.FM_AIM_ONLY): 'aimed', else the click as the stock look clicks: 'clicked'.
local M = X4LAN_MISSION_BOT
if M and M.suit_seat_look and not M.FM_SEAT_OLD then
  M.FM_SEAT_OLD = M.suit_seat_look
  M.SUIT_SEAT_TURNS = 1
  M.FM_SEAT_ROWS = {0, 0.12}
  function M.suit_seat_look(ctx, ship, passed)
    local gate = ctx.tools.gate
    local look = {done = false, result = nil, stage = 'look', turns = 0, steps = 0, ticks = 0}
    local seated = nil
    if type(ctx.tools.foot_where) == 'function' then
      local ok, where = pcall(ctx.tools.foot_where)
      local occ = ok and tostring(where):match('occupied=(%S+)') or nil
      if occ and occ ~= '0' and occ ~= 'nil' and occ ~= '-' then seated = occ end
    end
    local old = (not seated) and M.FM_SEAT_OLD(ctx, ship, passed) or nil
    local S, click_how, click_wait = nil, nil, 0
    local function click(value)
      if click_how == nil then
        if type(gate.pilot_stock_local) == 'function' and gate.pilot_stock_local('state', M.SUIT_SEAT_CLICK, value) == 1 then
          click_how = 'local'
          return
        end
        click_how = 'record'
      elseif click_how == 'local' then
        gate.pilot_stock_local('state', M.SUIT_SEAT_CLICK, value)
        return
      end
      gate.pilot_stock_inject('state', M.SUIT_SEAT_CLICK, value)
    end
    local function finish(result)
      look.done, look.result = true, result
    end
    function look.release()
      if old then old.release() end
      if S then S.release() end
      if look.stage == 'click' then click(0); look.stage = 'released' end
    end
    function look.step(tick)
      if look.done then return nil end
      look.ticks = tick
      if seated then
        finish('seated')
        return 'suit_seat seated occupied=' .. seated
      end
      if old and not old.done then
        local row = old.step(tick)
        look.stage, look.turns, look.steps = old.stage, old.turns, old.steps
        if old.done then
          if old.result ~= 'no_seat' then
            look.seat, look.how = old.seat, old.how
            finish(old.result)
            return row
          end
          local facing = ctx.tools.foot_facing
          S = X4LAN_FM_AIM.search({
            read = function()
              local seat = M.suit_seat_in_view(ctx, ship, passed)
              if seat then look.found = seat end
              return seat ~= nil, seat and (seat.name .. '@' .. seat.connection) or nil
            end,
            axis = function(axis, value) gate.pilot_stock_inject('range', axis, value) end,
            facing = facing and function() return (facing()) end or nil},
            X4LAN_FM_AIM.raster({full = true, rows = M.FM_SEAT_ROWS}), {limit = 2 * 2600})
          look.stage = 'look'
          return (row and (row .. ' | ') or '') .. 'suit_seat fine_search start'
        end
        return row
      end
      if look.stage == 'click' then
        click_wait = click_wait - 1
        if click_wait <= 0 then
          click(0)
          look.how = click_how
          look.stage = 'clicked'
          finish('clicked')
          return 'suit_seat clicked how=' .. tostring(click_how)
        end
        return nil
      end
      local row = S.step()
      if S.done then
        if S.result == 'aimed' and look.found then
          look.seat = look.found
          if M.FM_AIM_ONLY then
            finish('aimed')
            return row .. ' | suit_seat aimed id=' .. look.seat.id .. ' connection=' .. look.seat.connection
          end
          click(1)
          click_wait = M.SUIT_SEAT_CLICK_TICKS
          look.stage = 'click'
          return row .. ' | suit_seat found id=' .. look.seat.id .. ' connection=' .. look.seat.connection
        end
        finish('aim_failed')
      end
      return row
    end
    return look
  end
end

-- The person: K.person_talk with its fines capped (FM_TALK_FINES) and, once it faces the person and has tilted the view
-- to the head, the closing search in place of its pitch-only sweep: rows a little lower each, yaw FM_TALK_WIDTH either
-- side, first toward the side the facing's error points to. The hit is what the stock sweep takes (the person picked, or
-- any person the crosshair offers X4's first-person talk on); the click after it is the stock one ('talk_click',
-- 'talk_result'). No hit: 'talk_failed aim_failed ...' (RIG in the report).
local function fm_is_figure(tools, comp)
  local env = tools and tools.env
  if not comp or not env or not env.GetComponentData or not env.ConvertStringToLuaID then return false end
  local ok, macro = pcall(function() return env.GetComponentData(env.ConvertStringToLuaID(comp), 'macro') end)
  return ok and type(macro) == 'string' and macro:find('^x4lan_figure_') ~= nil
end
FMA.is_figure = fm_is_figure
local K = X4LAN_UI_REPLAY_CORE
if K and K.person_talk and not K.FM_TALK_OLD then
  K.FM_TALK_OLD = K.person_talk
  K.FM_TALK_FINES, K.FM_TALK_WIDTH, K.FM_TALK_ROWS = 6, 0.45, {0, 0.1, 0.2, 0.3}
  function K.person_talk(tools, metres, mode)
    local T = K.FM_TALK_OLD(tools, metres, mode)
    local old_step, capped, S = T.step, false, nil
    local old_release = T.release
    function T.release()
      if S then S.release() end
      return old_release()
    end
    function T.step(i)
      if T.done then return nil end
      if T.phase == 'turn' and not capped then
        capped = true
        T.fines = math.max(T.fines or 0, (K.UI_FINES or 40) - K.FM_TALK_FINES)
      end
      if T.phase ~= 'sweep' or (not S and T.pulse) then
        local row = old_step(i)
        if row and row:find('^talk_faces') then
          T.fm_err = tonumber(row:match('error=(%-?[%d%.]+)'))
        end
        return row
      end
      if not S then
        S = X4LAN_FM_AIM.search({
          read = function()
            local r = K.crosshair_read(tools)
            T.fm_last = r
            -- another player's stand-in figure (macro x4lan_figure_*) also shows 'Talk' but has nothing to say: not a
            -- hit (measured rc3 B1i 13 Dec: P2's search stopped on P1's figure in front of the person, UI_TALK result=figure)
            local hit = r and (r.comp == T.person.id or (r.text:find('name=Talk possible=true', 1, true) and
              r.text:find('type=firstperson', 1, true) and not fm_is_figure(tools, r.comp))) and true or false
            return hit, r and r.text or nil
          end,
          axis = function(axis, value) tools.gate.pilot_stock_inject('range', axis, value) end,
          facing = tools.foot_facing and function() return (tools.foot_facing()) end or nil},
          X4LAN_FM_AIM.raster({width = K.FM_TALK_WIDTH, rows = K.FM_TALK_ROWS, side = (T.fm_err or 0) >= 0 and 1 or -1}),
          {limit = 1800})
      end
      local row = S.step()
      if S.done then
        if S.result == 'aimed' and T.fm_last then
          T.hit = T.fm_last
          if mode == 'aim' then T.done = true else T.phase = 'click'; T.ticks = 0 end
          return 'talk_aimed fm_search ' .. T.fm_last.text .. ' | ' .. row
        end
        T.done = true
        return 'talk_failed aim_failed (the crosshair never named ' .. tostring(T.person.id) .. ') ' .. row
      end
      return row
    end
    return T
  end
end
