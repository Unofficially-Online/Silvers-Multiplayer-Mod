-- A player's sit-down after a suit trip, for the mission bot's suit rule (tools/dev/native_gate_bot_suit.lua):
-- functions only, no rule. Back aboard, the player stands in the ship; the get-up key does nothing on foot (X4 for
-- player 1, players/on_foot/pilot_foot_slots.h pfslot_get_up for players 2..N). A person sits down by looking at the pilot
-- seat and clicking it, and so does the bot: it turns on the spot a step at a time with the walking turn key (recorded,
-- replayed on every client in this player's scope, as the foot walks are), reads X4's crosshair after each step, and
-- when the crosshair names a control position of its own ship (GetCompSlotControlPosition on the crosshair's component
-- and connection) it clicks (TARGETMOUSE_SELECT as this client's own input, gate.pilot_stock_local, as K.transporter_ui
-- clicks the booth button: X4's handler then runs the seat's U::ControlPositionAction, which presentation/ui/menus/ui_compslot.h
-- allows for slot 1 and captures as 'slot 1's seat at the apply', and for a slot 2..N on its own ship's seat records as
-- its sit-down). A full turn without the seat tilts the view down a little (pulses of the FP_PITCH axis) and turns
-- again; after the last turn the view is tilted back up and the look ends. The look needs every tick: the rule hands it
-- to the bot as its flights are handed over (ctx.state.docker); its rows are the bot's 'MT_BOT dock suit_seat ...'
-- rows. Everything but the keys and the click only reads.
local M = X4LAN_MISSION_BOT
local ffi = require('ffi')

for _, line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { uint32_t messageID; bool obstructed; } CrosshairMessage;',
  'CrosshairMessage GetCurrentCrosshairMessage();',
  'typedef struct { uint64_t poiID; UniverseID componentID; const char* messageType; const char* connectionName; ' ..
   'bool isAssociative; bool isMissionTarget; bool isPriorityMissionTarget; bool showIndicator; ' ..
   'bool hasAdditionalOffset; } MessageDetails3;',
  'MessageDetails3 GetMessageDetails3(const uint32_t messageid);',
  'const char* GetCompSlotControlPosition(UniverseID componentid, const char* connectionname);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);'}) do
 pcall(ffi.cdef, line)
end

M.SUIT_SEAT_TURN_KEY = 29           -- FP_TURN_RIGHT, a walking state (X4 turns about 0.2333 rad a tick on foot)
M.SUIT_SEAT_PITCH_AXIS = 0xe        -- FP_PITCH, a walking axis: above 0 looks down
M.SUIT_SEAT_CLICK = 0x82            -- TARGETMOUSE_SELECT: a left click on foot (K.UI_SELECT)
M.SUIT_SEAT_STEP_TICKS = 1          -- ticks the turn key is held per step
M.SUIT_SEAT_SETTLE_TICKS = 6        -- ticks the view takes to settle before the crosshair is read
M.SUIT_SEAT_STEPS = 27              -- steps of one full turn
M.SUIT_SEAT_TILT_PULSES = 15        -- pitch pulses down after a full turn without the seat (about 12 degrees)
M.SUIT_SEAT_PULSE_GAP = 2           -- ticks between two pulses (held longer, X4's view speeds up: K.UI_PULSE_GAP)
M.SUIT_SEAT_TURNS = 4               -- full turns at most, each a little lower
M.SUIT_SEAT_CLICK_TICKS = 2         -- ticks the click is held
M.SUIT_SEAT_LIMIT = 2400            -- ticks a look may take

local function text_of(value)
 if value == nil then
  return ''
 end
 if type(value) == 'string' then
  return value
 end
 return ffi.string(value)
end

-- The ship's digits of a component (itself when it is the ship), or nil.
local function ship_of(ctx, component)
 local ok, ship = pcall(ctx.C.GetContextByClass, component, 'ship', true)
 if ok and tonumber(ship) ~= 0 then
  return ctx.plain(ship)
 end
 return nil
end

-- Whether a component's connection is a control position (a seat). Without the call (an older build, a test world)
-- any action X4 calls possible on the own ship counts.
local function is_seat(ctx, component, connection)
 local ok, position = pcall(ctx.C.GetCompSlotControlPosition, component, connection)
 if not ok then
  return true
 end
 return text_of(position) ~= ''
end

-- What X4's crosshair is on, when that is a seat of the own ship (`ship`, digits) that X4 calls possible and that no
-- earlier click of this trip passed (`passed`: connections that did not seat the player): {id, connection}; else nil.
function M.suit_seat_in_view(ctx, ship, passed)
 local ok, message = pcall(ctx.C.GetCurrentCrosshairMessage)
 local id = ok and message and tonumber(message.messageID) or 0
 if id == 0 then
  return nil
 end
 local ok_details, details = pcall(ctx.C.GetMessageDetails3, id)
 if not ok_details or details == nil then
  return nil
 end
 if ship_of(ctx, details.componentID) ~= ship then
  return nil
 end
 local connection = text_of(details.connectionName)
 if passed[connection] then
  return nil
 end
 if not is_seat(ctx, details.componentID, connection) then
  return nil
 end
 local ok_info, name, possible = pcall(ctx.env.GetActionInfo, id)
 if not ok_info or not (possible == true or tostring(possible) == 'true') then
  return nil
 end
 return {id = id, connection = connection, name = tostring(name)}
end

-- The keys of the look: the turn key is the module's tap key while it is held (ctx.state.key, no end of its own), so
-- the bot's stop() lets it go when the window ends during a look.
local function turn_key(ctx, on)
 local state = ctx.state
 local value = on and 1 or 0
 if on then
  if state.key and state.key ~= M.SUIT_SEAT_TURN_KEY and state.key_until ~= math.huge then
   ctx.tools.gate.pilot_stock_inject('state', state.key, 0)
  end
  state.key = M.SUIT_SEAT_TURN_KEY
  state.key_until = math.huge
 elseif state.key == M.SUIT_SEAT_TURN_KEY then
  state.key = nil
 end
 ctx.tools.gate.pilot_stock_inject('state', M.SUIT_SEAT_TURN_KEY, value)
end

-- A look for the seat: {step(tick), done, result ('clicked' or 'no_seat'), seat, how, release}.
function M.suit_seat_look(ctx, ship, passed)
 local gate = ctx.tools.gate
 -- the first read before the first step: the seat may be in view already
 local look = {done = false, result = nil, stage = 'settle', wait = M.SUIT_SEAT_SETTLE_TICKS, steps = 0, turns = 0,
  tilted = 0, turning = false, pulse_on = false, ticks = 0}
 local stages = {}

 -- The click as this client's own input; a gate without it: as a recorded one (as K.transporter_ui clicks).
 local function click(value)
  if look.how == nil then
   local has_local = type(gate.pilot_stock_local) == 'function'
   if has_local and gate.pilot_stock_local('state', M.SUIT_SEAT_CLICK, value) == 1 then
    look.how = 'local'
    return
   end
   look.how = 'record'
  elseif look.how == 'local' then
   gate.pilot_stock_local('state', M.SUIT_SEAT_CLICK, value)
   return
  end
  gate.pilot_stock_inject('state', M.SUIT_SEAT_CLICK, value)
 end

 local function finish(result)
  look.release()
  look.done = true
  look.result = result
 end

 -- the view tilted by `count` pulses (+1 down, -1 up), then `after`: 'settle' (the look goes on) or 'end'
 local function start_tilt(value, count, after)
  look.tilt_value = value
  look.tilt_left = count
  look.after_tilt = after
  look.wait = 0
  look.stage = 'tilt'
 end

 function stages.turn()
  turn_key(ctx, true)
  look.turning = true
  look.wait = M.SUIT_SEAT_STEP_TICKS
  look.stage = 'turning'
 end

 function stages.turning()
  look.wait = look.wait - 1
  if look.wait <= 0 then
   turn_key(ctx, false)
   look.turning = false
   look.wait = M.SUIT_SEAT_SETTLE_TICKS
   look.stage = 'settle'
  end
 end

 function stages.settle()
  look.wait = look.wait - 1
  if look.wait <= 0 then
   look.stage = 'look'
  end
 end

 function stages.look()
  local seat = M.suit_seat_in_view(ctx, ship, passed)
  if seat then
   look.seat = seat
   click(1)
   look.wait = M.SUIT_SEAT_CLICK_TICKS
   look.stage = 'click'
   return 'suit_seat found id=' .. seat.id .. ' connection=' .. seat.connection .. ' steps=' .. look.steps ..
    ' turns=' .. look.turns
  end
  look.steps = look.steps + 1
  if look.steps < M.SUIT_SEAT_STEPS then
   look.stage = 'turn'
   return nil
  end
  look.steps = 0
  look.turns = look.turns + 1
  if look.turns >= M.SUIT_SEAT_TURNS then
   start_tilt(-1, look.tilted, 'end')
   return nil
  end
  start_tilt(1, M.SUIT_SEAT_TILT_PULSES, 'settle')
  return nil
 end

 function stages.tilt()
  if look.pulse_on then
   gate.pilot_stock_inject('range', M.SUIT_SEAT_PITCH_AXIS, 0)
   look.pulse_on = false
   look.wait = M.SUIT_SEAT_PULSE_GAP
   return nil
  end
  if look.wait > 0 then
   look.wait = look.wait - 1
   return nil
  end
  if look.tilt_left <= 0 then
   if look.after_tilt == 'end' then
    finish('no_seat')
    return 'suit_seat no_seat turns=' .. look.turns
   end
   look.wait = M.SUIT_SEAT_SETTLE_TICKS
   look.stage = 'settle'
   return nil
  end
  gate.pilot_stock_inject('range', M.SUIT_SEAT_PITCH_AXIS, look.tilt_value)
  look.pulse_on = true
  look.tilt_left = look.tilt_left - 1
  look.tilted = look.tilted + look.tilt_value
  return nil
 end

 function stages.click()
  look.wait = look.wait - 1
  if look.wait <= 0 then
   click(0)
   look.stage = 'clicked'
   finish('clicked')
   return 'suit_seat clicked how=' .. look.how
  end
  return nil
 end

 function look.release()
  if look.turning then
   turn_key(ctx, false)
   look.turning = false
  end
  if look.pulse_on then
   gate.pilot_stock_inject('range', M.SUIT_SEAT_PITCH_AXIS, 0)
   look.pulse_on = false
  end
  if look.stage == 'click' then
   click(0)
   look.stage = 'released'
  end
 end

 function look.step(tick)
  if look.done then
   return nil
  end
  look.ticks = tick
  local row = stages[look.stage]()
  if not look.done and tick >= M.SUIT_SEAT_LIMIT then
   finish('no_seat')
   return 'suit_seat limit after=' .. tick
  end
  return row
 end

 return look
end

-- The interact menu's way to the seat, a person's other way (the chair's "Take Command of Ship"): the slot of the
-- player's cockpit, room or ship that X4 names a pilot's control position for, and its seat action (M.ship_seat,
-- native_gate_bot_ship_find.lua), performed as the menu performs it (PerformCompSlotPlayerAction: slot 1's seat at the
-- apply, a slot 2..N's own seat its sit-down, presentation/ui/menus/ui_compslot.h). A seat its ship's NPC pilot holds takes a second
-- click: the first sends the NPC away and the player stays on foot (X4's ControlPositionAction; players/slots/pilot_helm.h
-- for players 2..N). Live 4 Dec (two clients, 150 ms): player 1 seated by one click, player 2's click recorded and
-- replayed on both clients, its ship's NPC sent away. The look above needs no such slot but does not turn far enough:
-- one tick of the turn key turned the view about 0.016 rad (four full "turns" 1.3 rad, the same run). Returns the seat
-- performed on, or nil (no seat found, the module not loaded, or X4 refused the call).
function M.suit_seat_menu(ctx, ship)
 if type(M.ship_seat) ~= 'function' then
  return nil
 end
 local ok, seat = pcall(M.ship_seat, ctx, ship)
 if not ok or not seat then
  return nil
 end
 local done = pcall(function()
  return ctx.C.PerformCompSlotPlayerAction(seat.slot, seat.id)
 end)
 if not done then
  return nil
 end
 return seat
end

-- Hands a look to the bot's per-tick slot (as the suit's flights: ctx.state.docker). Returns the look.
function M.suit_seat_start(ctx, ship, passed)
 local look = M.suit_seat_look(ctx, ship, passed)
 ctx.state.docker = look
 ctx.state.dock_i = 0
 ctx.state.dock_station = nil
 ctx.state.suit_seat_look = look
 return look
end
