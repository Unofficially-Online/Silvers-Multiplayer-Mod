-- The spacesuit's flight for the mission bot's suit rule (tools/dev/native_gate_bot_suit.lua): functions only, no
-- rule. A person flies a suit with its flight keys; so does the bot, as the script op suit_home does (K.suit_fly in
-- tools/dev/native_gate_ui_replay_core.lua, proven live for slots 1 and 2, 15 Nov): the keys are states of this
-- client's own record (gate.pilot_stock_inject, captured as a person's key is and replayed on every client in this
-- player's scope), chosen every tick from where the target is in the suit's frame. Strafe right/left/up/down centres
-- the target on the suit's forward axis (the suit is not turned), the throttle moves the suit along that axis until
-- the target is `standoff` metres ahead. The throttle is a set point (X4 keeps the speed a held key set), so its key
-- ticks are counted and wound back to zero before a flight ends. The set point here grows with the distance left
-- (K.suit_fly's fixed ten ticks crawl over the hundreds of metres a parked ship can be from a satellite).
-- A flight runs every tick, so the rule hands it to the bot as its docking flight is handed over (ctx.state.docker:
-- the bot steps it every tick and asks no rule until it is done); its rows are the bot's 'MT_BOT dock suit_fly ...'
-- rows. Reads only (positions, classes); the keys are the only world-changing calls.
local M = X4LAN_MISSION_BOT
local ffi = require('ffi')

if not pcall(ffi.typeof, 'UIPosRot') then
 pcall(ffi.cdef, 'typedef struct {float x,y,z,yaw,pitch,roll;} UIPosRot;')
end
for _, line in ipairs({
  'typedef uint64_t UniverseID;',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'UniverseID GetPlayerOccupiedShipID(void);',
  'bool IsComponentClass(UniverseID componentid, const char* classname);'}) do
 pcall(ffi.cdef, line)
end

-- The flight keys (the stock record's state ids, as K.suit_fly holds them).
M.SUIT_KEY_LEFT = 6
M.SUIT_KEY_RIGHT = 7
M.SUIT_KEY_UP = 8
M.SUIT_KEY_DOWN = 9
M.SUIT_KEY_FASTER = 13
M.SUIT_KEY_SLOWER = 14
M.SUIT_KEYS = {M.SUIT_KEY_LEFT, M.SUIT_KEY_RIGHT, M.SUIT_KEY_UP, M.SUIT_KEY_DOWN, M.SUIT_KEY_FASTER, M.SUIT_KEY_SLOWER}
M.SUIT_SIDE_DEADBAND = 1.0          -- metres off the forward axis before a strafe key is held (K.suit_fly's)
M.SUIT_ARRIVE_SIDE = 1.5            -- metres off the axis that count as on it
M.SUIT_ARRIVE_AHEAD = 4.0           -- metres from the standoff that count as there (no throttle within them)
M.SUIT_METRES_PER_THROTTLE = 4.0    -- metres still to fly per tick of the throttle set point
M.SUIT_THROTTLE_MAX = 40            -- throttle ticks forward at most
M.SUIT_THROTTLE_BACK = 12           -- throttle ticks backward at most
M.SUIT_PASS_AHEAD = 5.0             -- metres: a target nearer ahead than this is beside or behind the suit
M.SUIT_PASS_CLEARANCE = 5.0         -- metres kept off the line to a target the suit backs past
M.SUIT_FLY_LIMIT = 1800             -- ticks one flight to a target may take (60 s)
M.SUIT_HOME_LIMIT = 2700            -- ticks the flight home may take (90 s)
M.SUIT_ROW_TICKS = 60               -- ticks between two rows of a flight

-- Where a target is, seen from the suit: metres right, up and ahead in the suit's frame, or nil when a position cannot
-- be read. The frame is the suit's yaw only, as the probe's tools.suit_delta reads the way home (a scripted suit stays
-- close to upright; X4's sector frame: x right, y up, z ahead at yaw 0).
function M.suit_delta(C, suit, target)
 local ok, suit_pose = pcall(C.GetObjectPositionInSector, suit)
 local ok_target, target_pose = pcall(C.GetObjectPositionInSector, target)
 if not (ok and ok_target and suit_pose and target_pose) then
  return nil
 end
 local dx = target_pose.x - suit_pose.x
 local dy = target_pose.y - suit_pose.y
 local dz = target_pose.z - suit_pose.z
 local sine = math.sin(suit_pose.yaw)
 local cosine = math.cos(suit_pose.yaw)
 return {right = dx * cosine - dz * sine, up = dy, ahead = dx * sine + dz * cosine}
end

-- The suit the player is in (UniverseID), or nil when the player is in none.
function M.suit_of_player(C)
 local ok, ship = pcall(C.GetPlayerOccupiedShipID)
 if not ok or tonumber(ship) == 0 then
  return nil
 end
 local ok_class, is_suit = pcall(C.IsComponentClass, ship, 'spacesuit')
 if ok_class and is_suit then
  return ship
 end
 return nil
end

-- The throttle key a flight holds is the module's tap key meanwhile (ctx.state.key, with no end of its own), so the
-- bot's stop() lets it go when the drive window ends during a flight: the throttle is the key that keeps changing the
-- suit's set point. A tap of the fight's under way (another key) is let go first, as the module's own tap does. The
-- strafe keys have no such slot: a window that ends during a flight leaves them held in this client's record until
-- the module's stop() can call a running flight's release() (a shared change).
M.SUIT_THROTTLE_KEYS = {[M.SUIT_KEY_FASTER] = true, [M.SUIT_KEY_SLOWER] = true}

function M.suit_mirror_key(ctx, key, value)
 local state = ctx.state
 if not M.SUIT_THROTTLE_KEYS[key] then
  return
 end
 if value == 1 then
  local other_tap = state.key and state.key ~= key and state.key_until ~= math.huge
  if other_tap then
   ctx.tools.gate.pilot_stock_inject('state', state.key, 0)
  end
  state.key = key
  state.key_until = math.huge
 elseif state.key == key then
  state.key = nil
 end
end

-- The throttle set point (in key ticks) for the metres still to fly along the axis: none within M.SUIT_ARRIVE_AHEAD,
-- else at least one tick towards the place and more the farther it is.
local function throttle_wanted(metres)
 if math.abs(metres) <= M.SUIT_ARRIVE_AHEAD then
  return 0
 end
 local ticks = metres / M.SUIT_METRES_PER_THROTTLE
 if ticks >= 0 then
  ticks = math.ceil(ticks)
 else
  ticks = math.floor(ticks)
 end
 return math.max(-M.SUIT_THROTTLE_BACK, math.min(M.SUIT_THROTTLE_MAX, ticks))
end

-- Whether the suit is where it was sent: on the target's axis, the standoff ahead.
local function arrived(delta, metres)
 return math.abs(delta.right) <= M.SUIT_ARRIVE_SIDE and math.abs(delta.up) <= M.SUIT_ARRIVE_SIDE and
  math.abs(metres) <= M.SUIT_ARRIVE_AHEAD
end

-- A flight of the player's suit: spec.target (UniverseID) and spec.standoff (metres ahead of the suit to stop at),
-- spec.limit (ticks), spec.home (the ship the suit left: it ends when X4 has taken the player in, never by place).
-- Returns {step=function(tick), done, result, last, release}: step(1), step(2), ... once per tick, a row now and then;
-- result 'arrived', 'home' (the player is in no suit any more), 'limit', 'no_suit' or 'no_pose'.
function M.suit_flight(ctx, spec)
 local C = ctx.C
 local inject = ctx.tools.gate.pilot_stock_inject
 local flight = {done = false, held = {}, throttle = 0, unwinding = false, result = nil, last = nil}

 local function hold(key, on)
  local value = on and 1 or 0
  if (flight.held[key] or 0) ~= value then
   flight.held[key] = value
   M.suit_mirror_key(ctx, key, value)
   inject('state', key, value)
  end
 end

 local function release()
  for _, key in ipairs(M.SUIT_KEYS) do
   hold(key, false)
  end
 end
 flight.release = release

 local function finish(result, tick)
  release()
  flight.done = true
  flight.result = result
  return 'suit_fly ' .. result .. ' after=' .. tick
 end

 -- the throttle set point one tick towards `wanted`
 local function throttle_towards(wanted)
  local faster = flight.throttle < wanted
  local slower = flight.throttle > wanted
  hold(M.SUIT_KEY_FASTER, faster)
  hold(M.SUIT_KEY_SLOWER, slower)
  if faster then
   flight.throttle = flight.throttle + 1
  elseif slower then
   flight.throttle = flight.throttle - 1
  end
 end

 local function centre(delta)
  hold(M.SUIT_KEY_RIGHT, delta.right > M.SUIT_SIDE_DEADBAND)
  hold(M.SUIT_KEY_LEFT, delta.right < -M.SUIT_SIDE_DEADBAND)
  hold(M.SUIT_KEY_UP, delta.up > M.SUIT_SIDE_DEADBAND)
  hold(M.SUIT_KEY_DOWN, delta.up < -M.SUIT_SIDE_DEADBAND)
 end

 -- Beside or behind the suit the target is not centred (the suit backs past it): it is kept at the clearance off the
 -- line, above or below the suit, until it is ahead again.
 local function keep_clear(delta)
  hold(M.SUIT_KEY_RIGHT, false)
  hold(M.SUIT_KEY_LEFT, false)
  local off_line = math.sqrt(delta.right ^ 2 + delta.up ^ 2)
  local clear = off_line >= M.SUIT_PASS_CLEARANCE
  hold(M.SUIT_KEY_DOWN, not clear and delta.up >= 0)
  hold(M.SUIT_KEY_UP, not clear and delta.up < 0)
 end

 local function row(delta)
  return string.format('suit_fly d=%.0f/%.0f/%.0f throttle=%d', delta.right, delta.up, delta.ahead, flight.throttle)
 end

 function flight.step(tick)
  if flight.done then
   return nil
  end
  local suit = M.suit_of_player(C)
  if not suit then
   return finish(spec.home and 'home' or 'no_suit', tick)
  end
  local delta = M.suit_delta(C, suit, spec.target)
  if not delta then
   return finish('no_pose', tick)
  end
  flight.last = delta
  if tick >= spec.limit then
   flight.unwinding = true
  end
  if flight.unwinding then
   -- the strafes let go, the throttle back to zero, then the end
   hold(M.SUIT_KEY_RIGHT, false)
   hold(M.SUIT_KEY_LEFT, false)
   hold(M.SUIT_KEY_UP, false)
   hold(M.SUIT_KEY_DOWN, false)
   throttle_towards(0)
   if flight.throttle == 0 then
    return finish('limit', tick)
   end
   return nil
  end
  local metres = delta.ahead - spec.standoff
  if spec.home or delta.ahead >= M.SUIT_PASS_AHEAD then
   centre(delta)
  else
   keep_clear(delta)
  end
  throttle_towards(throttle_wanted(metres))
  if not spec.home and flight.throttle == 0 and arrived(delta, metres) then
   return finish('arrived', tick)
  end
  if tick % M.SUIT_ROW_TICKS == 0 then
   return row(delta)
  end
  return nil
 end

 return flight
end

-- Hands a flight to the bot's per-tick slot (the one its docking flight uses: ctx.state.docker, stepped every tick from
-- 1, no rule asked until it is done). Returns the flight.
function M.suit_fly_start(ctx, spec)
 local flight = M.suit_flight(ctx, spec)
 ctx.state.docker = flight
 ctx.state.dock_i = 0
 ctx.state.dock_station = nil
 ctx.state.suit_flight = flight
 return flight
end
