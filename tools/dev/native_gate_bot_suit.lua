-- The spacesuit (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; the flight in
-- native_gate_bot_suit_flight.lua, the tools in native_gate_bot_suit_tools.lua, slot 1's sit-down in
-- native_gate_bot_suit_seat.lua). Missions whose step is done
-- outside the ship (playbooks of 23 Nov: GM_RepairObject, GM_RepairSignalLeaks, the guilds' Maintain_Satellites
-- threads, GM_Scan's hardened module, the plots' "Use Spacesuit", "Launch: EMP to Create Signal Leak", limpet mines
-- and leak scans). Live 23 Nov the bot flew to such a target and answered 'near' for the rest of the window
-- (GM_RepairSignalLeaks: the station's data leak, 'action=near' from 4659 m on). A person parks next to the target,
-- stands up, leaves through the transporter's "Use Spacesuit", flies the suit there, picks the tool and holds the
-- trigger, then flies home and docks; so does the bot, with the same calls:
--   park   satellites: the fight's throttle taps take the ship within M.SUIT_PARK_RANGE (ctx.close_in) and back to
--          rest; anything else: the ship stops where it is (stations, docks and modules are not flown into: a far
--          big target is the suit's flight, which keeps a target the trip began for in reach); a data leak farther
--          than M.SUIT_TAKE_RANGE: its approach by ways (the autopilot to the leak, the autopilot to its station,
--          then the throttle taps towards the leak with the guns off), the next way when the autopilot is no longer
--          on or the distance has not fallen for M.SUIT_APPROACH_PATIENCE readings; a way that ends with the leak
--          within M.SUIT_REACH stops there (the suit flies the rest), after the last way the leak is given up (X4's
--          autopilot to a station stops at its safe distance: live 23 Nov 4659 to 5090 m from the station)
--   getup  the items the job needs (BotGive, into the inventory the suit is made from), the stop key (0x7b) and
--          the get-up key (0x115, INPUT_ACTION_GET_UP: the stock record; slot 1 X4's own player, slots 2..N
--          players/on_foot/pilot_foot_slots.h)
--   out    walking: the transporter menu's "Use Spacesuit" (TransportPlayerToTarget with the probe's
--          tools.suit_target(), the zone of the ship; presentation/ui/menus/ui_compslot.h captures it; the ship is noted as the
--          way home), as the script op suit_out does
--   equip  in the suit: the target as the soft target (SetSofttarget), the tool's weapon group (the ship menu's
--          SetDefensibleActiveWeaponGroup, a group of its own made by SetWeaponGroup), the launcher's bombs
--          (SetAmmoOfWeapon), the scan mode for a leak scan (StartPlayerActivity('scan'))
--   fly    the suit's flight keys to the tool's standoff in front of the target (M.suit_flight, every tick)
--   work   repair: the trigger held with the aim assist (ctx.guns) while the target's hull rises; bombs: the
--          trigger pressed at one reading and let go at the next; trigger: the same with the secondary trigger (a
--          placed limpet's detonation); scan and look: held in place. A suit that drifted off its place flies back
--          (after M.SUIT_REFLIES flights back that did not arrive it works from where it is). Feedback: no progress
--          for M.BOT_TRY_READINGS readings (M.SUIT_SLOW_READINGS where only the objective's end tells), the next way
--          (2 the group key instead of the menu, 3 half the standoff, 4 the other bomb type); a new target within
--          M.SUIT_REACH of the suit: equip again; farther: home
--   home   nothing for the suit any more (after M.SUIT_LINGER_READINGS readings): RequestDockAt on the ship left
--          (the probe's tools.home_id()) and the flight into it until X4 has taken the player in (as the op
--          suit_home); M.SUIT_TRIES flights at most, and no ship to go home to ends the trip (the suit is then
--          left to other rules and is not taken again by this bot). A job given up for want of its tool in the
--          suit (no launcher) first gives the job's items, goes home and gets out again, once: X4 makes slot 1's
--          suit from the inventory
--   seat   aboard and walking: every slot looks for its seat and clicks it, as a person does (M.suit_seat_look,
--          native_gate_bot_suit_seat.lua: the turn key until X4's crosshair names a control position of the own
--          ship, then the click as this client's own input; for a slot 2..N presentation/ui/menus/ui_compslot.h makes the click
--          its sit-down), M.SUIT_TRIES looks, then it gives up with a row and stays on foot. The get-up key does
--          nothing on foot, for player 1 (X4) as for players 2..N (players/on_foot/pilot_foot_slots.h)
-- The jobs, by X4's objective type (the objective reader's ctx.objective_type) and the target's class:
--   repair  objective repair (or the mission's 'repair' word) on a satellite or a data leak: the repair laser
--   out     objective usespacesuit: into the suit only (the next step says what for)
--   emp     objective launch whose text is the stock "Launch: EMP to Create Signal Leak" {30220,3007}: an EMP
--           limpet
--   limpet  any other objective launch (the Boron asteroid) and objective deploy on a dock (the Hatikvah pier):
--           limpet mines
--   trigger objective trigger, in the suit: a placed bomb detonated by the secondary trigger
--   scan    objective scan of a data leak, in the suit: the scan mode next to it (never for a repair: a scanned
--           mission leak fails GM_RepairSignalLeaks)
--   look    objective find of a station module in a scan mission: the suit next to it, facing it (the object
--           scanner mk3)
-- Order 50: before the hunt (90) and the guidance flight (100), because "Use Spacesuit" has no target object (a
-- place for the built-ins) and because no ship rule may act while the player is in the suit (the guidance toggle,
-- the hunt's and the approach's autopilot, the fight's guns would steer the suit); its when holds only for the
-- objectives above within reach, for a trip of its own under way, and for a suit left out with a known way home, no
-- object near it and no other rule's suit trip under way (rule claim's, M.suit_other_trip). Never from a docked ship
-- (undocking is another rule's).
-- The reader 'suit' (order 20, after the objective reader) puts ctx.suit_in, ctx.suit_walking and ctx.suit_job for
-- every rule and 'suit=<stage>:<job>[:in|:walk]' into the row.
local M = X4LAN_MISSION_BOT
local ffi = require('ffi')

for _, line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { UniverseID component; const char* connection; } UIComponentSlot;',
  'void TransportPlayerToTarget(UIComponentSlot target);',
  'UniverseID GetPlayerContainerID(void);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'bool RequestDockAt(UniverseID containerid, bool checkonly);',
  'void StartPlayerActivity(const char* activityid);',
  'void StopPlayerActivity(const char* activityid);',
  'float GetDistanceBetween(UniverseID component1id, UniverseID component2id);'}) do
 pcall(ffi.cdef, line)
end

M.SUIT_ORDER = 50
M.SUIT_ACTION_GET_UP = 0x115        -- INPUT_ACTION_GET_UP (players/on_foot/pilot_foot.h PFOOT_GET_UP)
M.SUIT_ACTION_STOP = 0x7b           -- the stop key: the occupied ship's engine target to 0 (players/input/pilot_stock.h)
M.SUIT_OBJECTIVE_OUT = 'usespacesuit'
-- The objective types a suit job can come from ('' too: X4 named none, the mission's words decide).
M.SUIT_OBJECTIVES = {[''] = true, repair = true, launch = true, deploy = true, scan = true, trigger = true, find = true}
M.SUIT_EMP_TEXT = {30220, 3007}     -- "Launch: EMP to Create Signal Leak", the plots' EMP objective
M.SUIT_TAKE_RANGE = 1500            -- metres from the ship to a small target: the job begins (the bot's near range)
M.SUIT_BIG_TAKE_RANGE = 3000        -- metres from the ship to a station, a dock or a module: the job begins
M.SUIT_REACH = 2000                 -- metres the suit flies to a next target before it goes home for the ship
M.SUIT_PARK_RANGE = 400             -- metres from a satellite the ship parks at (ctx.close_in's M.BOT_CLOSE)
M.SUIT_PARK_READINGS = 30           -- readings the parking may take; then the ship stops where it is
M.SUIT_LEAK_WAYS = {'leak', 'station', 'taps'}   -- the ways of a far data leak's approach, in turn
M.SUIT_APPROACH_PATIENCE = 30       -- readings a way of the leak's approach may go without the distance falling
M.SUIT_APPROACH_GAIN = 25           -- metres the distance must fall to count as progress
M.SUIT_SEAT_WAIT_READINGS = 5       -- readings after a seat's click before the click counts as not seating
-- Other rules' suit trips (ctx.state fields that are set while one is under way): a suit left out then is theirs.
M.SUIT_OTHER_TRIPS = {'claim_phase'}
M.SUIT_SETTLE_READINGS = 2          -- readings between the stop key and the get-up key
M.SUIT_RETRY_READINGS = 3           -- readings between two exits (X4 makes the suit at once)
M.SUIT_GETUP_READINGS = 5           -- readings between two get-up keys (standing up takes some 200 ticks)
M.SUIT_TRIES = 3                    -- tries of the get-up, the exit and the sit-down
M.SUIT_LINGER_READINGS = 8          -- readings in the suit without a job before it goes home (the plot's next step)
M.SUIT_LINGER_REPAIR = 1            -- the same after a repair: GM_RepairObject ends 10 s after its last repair, and
                                    -- once the mission is gone the bot asks no rule (the suit would stay out)
M.SUIT_WAYS = 4                     -- ways of the work stage, tried in turn
M.SUIT_SLOW_READINGS = 10           -- readings without progress before the next way where only the objective tells
                                    -- (a leak's repair, a scan, a look: no hull rises on the way)
M.SUIT_REFLIES = 2                  -- flights back to the place that did not arrive before the suit works from there
M.SUIT_DRIFT_SIDE = 3.0             -- metres off the target's axis before the suit flies back
M.SUIT_DRIFT_AHEAD = 10.0           -- metres off the standoff before the suit flies back
M.SUIT_MIN_STANDOFF = 6.0           -- metres: the closest way never comes nearer
M.SUIT_STANDOFF = {repair = 20.0, leak = 15.0, emp = 50.0, limpet = 50.0, scan = 30.0, look = 60.0}
M.SUIT_BIG_HALF_MAX = 1000.0        -- metres of a big target's half size that are added to a bomb's standoff at most

-- ---------------------------------------------------------------------------------------------------------------------
-- What the player is in, and what the objective wants of the suit.

-- Whether this client's player is on foot (the gate's own answer, the same on every client at the same tick).
function M.suit_is_walking(ctx)
 local gate = ctx.tools.gate
 local slot = ctx.tools.own_slot
 if not (gate and gate.pilot_foot_walking and slot) then
  return false
 end
 local ok, walking = pcall(gate.pilot_foot_walking, slot)
 return ok and tonumber(walking) == 1
end

-- The class that decides the job: the bot's own reading, or one it does not read (a leak, a module, a dock).
function M.suit_class(ctx, target)
 if ctx.class == 'satellite' or ctx.class == 'station' then
  return ctx.class
 end
 for _, class in ipairs({'signalleak', 'module', 'dockingbay'}) do
  local ok, is_class = pcall(ctx.C.IsComponentClass, target, class)
  if ok and is_class then
   return class
  end
 end
 return ctx.class
end

-- Whether the objective's text is the plots' EMP launch (compared with the game's own text, none of it kept here).
function M.suit_emp_text(ctx)
 local read = ctx.env.ReadText
 if not read then
  return true
 end
 local ok, text = pcall(read, M.SUIT_EMP_TEXT[1], M.SUIT_EMP_TEXT[2])
 if not ok or type(text) ~= 'string' or text == '' then
  return true
 end
 return ctx.text == text or tostring(ctx.text):find(text, 1, true) ~= nil
end

-- The job's kind for an objective type and a target class, or nil.
function M.suit_kind(ctx, objective, class, in_suit)
 local repair = objective == 'repair' or (objective == '' and ctx.words.repair)
 if repair and (class == 'satellite' or class == 'signalleak') then
  return 'repair'
 end
 if objective == 'launch' then
  return M.suit_emp_text(ctx) and 'emp' or 'limpet'
 end
 if objective == 'deploy' and class == 'dockingbay' then
  return 'limpet'
 end
 if objective == 'scan' and class == 'signalleak' and in_suit then
  return 'scan'
 end
 if objective == 'trigger' and in_suit then
  return 'trigger'
 end
 if objective == 'find' and class == 'module' and M.any(ctx.words, M.BOT_SCAN_WORDS) then
  return 'look'
 end
 return nil
end

-- What the distances are measured from: the suit, the ship, or the ship the player walks in.
function M.suit_from(ctx)
 if ctx.has_ship then
  return ctx.ship
 end
 local ok, container = pcall(ctx.C.GetPlayerContainerID)
 if ok and tonumber(container) ~= 0 then
  return container
 end
 return nil
end

-- The sector of a component (its context of class sector), as digits, or nil.
local function sector_of(ctx, component)
 local ok, sector = pcall(ctx.C.GetContextByClass, component, 'sector', false)
 if ok and tonumber(sector) ~= 0 then
  return ctx.plain(sector)
 end
 return nil
end

-- Metres between two components in one sector, -1 in two sectors (or unread).
function M.suit_distance(ctx, from, target)
 if not from then
  return -1
 end
 local here = sector_of(ctx, from)
 local there = sector_of(ctx, target)
 if not here or here ~= there then
  return -1
 end
 return tonumber(ctx.C.GetDistanceBetween(from, target)) or -1
end

-- The standoff of a job: the tool's, and for a bomb on a big target half its size more (its centre is far inside), but
-- never farther than the target is now (a suit at the hull already only centres it).
local function standoff_of(ctx, kind, class, target, distance)
 if kind == 'repair' and class == 'signalleak' then
  return M.SUIT_STANDOFF.leak
 end
 local standoff = M.SUIT_STANDOFF[kind] or M.SUIT_STANDOFF.repair
 if kind == 'emp' or kind == 'limpet' then
  local ok, size = pcall(ctx.env.GetComponentData, ctx.lua_id(target), 'size')
  size = ok and tonumber(size) or 0
  standoff = standoff + math.min(size / 2, M.SUIT_BIG_HALF_MAX)
  if distance >= 0 then
   standoff = math.max(M.SUIT_MIN_STANDOFF, math.min(standoff, distance))
  end
 end
 return standoff
end

-- Whether the job is the one this trip began for (the ship stopped for it, so the suit flies to it however far).
local function trip_target(ctx, job)
 local state = ctx.state
 local current = state and state.suit_stage and state.suit_job
 if not current then
  return false
 end
 return current.kind == job.kind and current.target_id == job.target_id
end

-- Whether the job can begin from where the player is (on foot: as from its ship). Within the bot's own near range too
-- (ctx.near): there the approach has ended (for a station at 6000 m), and for a target of a hostile owner the fight
-- rule would shoot it (a satellite to repair, a station to put a bomb on; the fight's range is M.BOT_FIGHT_RANGE).
-- In the suit: within M.SUIT_REACH of the suit, or the trip's own target (the ship stopped short of a big one).
local function in_reach(ctx, job)
 local aboard = not ctx.suit_in and not ctx.suit_walking
 if aboard and ctx.has_ship and ctx.is_docked() then
  return false           -- no spacesuit out of a docked ship: undocking is another rule's
 end
 if job.kind == 'out' or job.kind == 'trigger' then
  return true
 end
 if job.distance < 0 then
  return false
 end
 if ctx.suit_in then
  return job.distance <= M.SUIT_REACH or trip_target(ctx, job)
 end
 if job.class == 'signalleak' then
  return true            -- the leak's own approach (the park stage): X4's autopilot may not take a leak
 end
 return job.distance <= job.take_range or ctx.near == true
end

-- Metres from the target within which the job begins (from the ship; ctx.near too), and the park range a satellite in
-- open space is closed in to (only a satellite: anything else is not flown into, the ship stops where it is).
local function take_range_of(kind)
 if kind == 'repair' then
  return M.SUIT_TAKE_RANGE
 end
 return M.SUIT_BIG_TAKE_RANGE
end

local function park_range_of(kind, class)
 if class == 'satellite' then
  return M.SUIT_PARK_RANGE
 end
 return take_range_of(kind)
end

-- The items the give cheat hands over for a job kind (M.SUIT_ITEMS), or nil.
local function items_of(kind)
 if kind == 'repair' or kind == 'emp' or kind == 'limpet' or kind == 'look' then
  return kind
 end
 return nil
end

-- The suit job the objective asks for now: {kind, class, target (UniverseID), target_id, standoff, distance, reach,
-- take_range, park_range (the ship closes in by the throttle taps to it), items (the give cheat's list)}, or nil.
function M.suit_job_of(ctx)
 local objective = ctx.objective_type or ''
 if objective == M.SUIT_OBJECTIVE_OUT then
  local out = {kind = 'out', class = ctx.class, target = nil, target_id = 'out', distance = 0, take_range = 0,
   park_range = 0}
  out.reach = in_reach(ctx, out)
  return out
 end
 if not M.SUIT_OBJECTIVES[objective] or not ctx.target or tonumber(ctx.target) == 0 then
  return nil
 end
 local class = M.suit_class(ctx, ctx.target)
 local kind = M.suit_kind(ctx, objective, class, ctx.suit_in)
 if not kind then
  return nil
 end
 local job = {kind = kind, class = class, target = ctx.target, target_id = ctx.target_id}
 job.distance = M.suit_distance(ctx, M.suit_from(ctx), ctx.target)
 job.standoff = standoff_of(ctx, kind, class, ctx.target, job.distance)
 job.take_range = take_range_of(kind)
 job.park_range = park_range_of(kind, class)
 job.items = items_of(kind)
 job.reach = in_reach(ctx, job)
 return job
end

M.reader{name = 'suit', order = 20, read = function(ctx)
 ctx.suit_in = false
 ctx.suit_walking = false
 ctx.suit_job = nil
 if not M.reading(ctx) then
  return
 end
 local state = ctx.state
 ctx.suit_in = M.suit_of_player(ctx.C) ~= nil
 ctx.suit_walking = M.suit_is_walking(ctx)
 ctx.suit_job = M.suit_job_of(ctx)
 if state.suit_stage or ctx.suit_job or ctx.suit_in then
  local where = ''
  if ctx.suit_in then
   where = ':in'
  elseif ctx.suit_walking then
   where = ':walk'
  end
  ctx.row_extra[#ctx.row_extra + 1] = 'suit=' .. (state.suit_stage or '-') .. ':' ..
   (ctx.suit_job and ctx.suit_job.kind or '-') .. where
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The stages.

local STAGES = {}
local WORKS = {}

-- The next stage: its reading count and its tries start again.
local function enter(state, stage)
 state.suit_stage = stage
 state.suit_count = 0
 state.suit_tries = 0
end

-- A try is due at a stage's first reading and every `every` readings after it.
local function due(state, every)
 return (state.suit_count - 1) % every == 0
end

local function key(ctx, action)
 ctx.tools.gate.pilot_stock_inject('action', action, 0)
end

-- The trip is over: the stage state goes (what was given and what failed stay for the mission).
function M.suit_end(ctx)
 local state = ctx.state
 state.suit_stage = nil
 state.suit_trip = nil
 state.suit_job = nil
 state.suit_flight = nil
 state.suit_standoff = nil
 state.suit_ammo = nil
 state.suit_targeted = nil
 state.suit_way = nil
 state.suit_best = nil
 state.suit_stuck = nil
 state.suit_idle = nil
 state.suit_pulse = nil
 state.suit_reflies = nil
 state.suit_autopilot = nil
 state.suit_approach_way = nil
 state.suit_approach_count = nil
 state.suit_approach_best = nil
 state.suit_approach_stuck = nil
 state.suit_leak_stop = nil
 state.suit_again = nil
 state.suit_seat_look = nil
 state.suit_seat_passed = nil
 state.suit_seat_clicked = nil
end

local function failed(state, job)
 if not (job and state.suit_failed) then
  return false
 end
 return state.suit_failed[job.kind .. ':' .. tostring(job.target_id)] or false
end

-- A job that cannot be done (no get-up, no exit, no tool): marked for this mission, the player back where it can fly.
local function fail(ctx, why)
 local state = ctx.state
 local job = state.suit_job or ctx.suit_job
 state.suit_failed = state.suit_failed or {}
 if job then
  state.suit_failed[job.kind .. ':' .. tostring(job.target_id)] = true
 end
 ctx.guns(false)
 if ctx.suit_in then
  enter(state, 'home')
 elseif ctx.suit_walking then
  enter(state, 'seat')
 else
  M.suit_end(ctx)
 end
 return 'failed ' .. why
end

-- The scan mode off when the suit job is not a scan (a mission leak that is scanned fails its repair mission).
local function scan_off(ctx)
 local state = ctx.state
 if not (state.suit_scan or state.scan) then
  return nil
 end
 pcall(ctx.C.StopPlayerActivity, 'scan')
 state.suit_scan = nil
 state.suit_scan_started = nil
 state.scan = false        -- the bot's scan rule starts the mode again when its own step comes
 return 'scan_off'
end

local function begin(ctx)
 local state = ctx.state
 state.suit_job = ctx.suit_job
 state.suit_way = 1
 state.suit_stuck = 0
 if ctx.suit_in then
  state.suit_trip = true
  enter(state, ctx.suit_job and ctx.suit_job.reach and 'equip' or 'home')
 elseif ctx.suit_walking then
  state.suit_trip = true
  enter(state, 'out')
 else
  enter(state, 'park')
 end
end

-- park: a data leak far off first by its approach (park_far_leak); a satellite by the throttle taps within
-- M.SUIT_PARK_RANGE and back to rest; then the stop key.

-- Where the autopilot of a leak's way flies to: the leak, or the station it is on (nil: the leak has none).
local function leak_destination(ctx, job, way)
 if way == 'leak' then
  return job.target
 end
 local ok, station = pcall(ctx.C.GetContextByClass, job.target, 'station', false)
 if ok and tonumber(station) ~= 0 then
  return station
 end
 return nil
end

-- The distance to the leak counted: a fall of M.SUIT_APPROACH_GAIN metres is progress, anything else a reading more
-- without it.
local function approach_progress(state, distance)
 local best = state.suit_approach_best
 if best == nil or distance < best - M.SUIT_APPROACH_GAIN then
  state.suit_approach_best = distance
  state.suit_approach_stuck = 0
  return
 end
 state.suit_approach_stuck = state.suit_approach_stuck + 1
end

-- Whether the way under way has come to its end: its autopilot is no longer on (after the reading that started it),
-- or the distance has not fallen for M.SUIT_APPROACH_PATIENCE readings.
local function approach_stalled(ctx, way)
 local state = ctx.state
 if way ~= 'taps' and state.suit_approach_count > 1 and not ctx.C.IsAutoPilotActive() then
  return 'autopilot_off'
 end
 if state.suit_approach_stuck >= M.SUIT_APPROACH_PATIENCE then
  return 'no_closer'
 end
 return nil
end

-- The ship's engines to rest at once (a leak given up: no taps or autopilot left on towards a station's hull).
local function halt(ctx)
 local state = ctx.state
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  state.follow = nil
 end
 state.taps = 0
 key(ctx, M.SUIT_ACTION_STOP)
end

-- One reading of a far leak's approach. Returns the row words, or nil when the ship is to stop where it is now (a way
-- ended with the leak within the suit's reach).
local function park_far_leak(ctx, job)
 local state = ctx.state
 state.suit_approach_way = state.suit_approach_way or 1
 state.suit_approach_count = (state.suit_approach_count or 0) + 1
 approach_progress(state, job.distance)
 local way = M.SUIT_LEAK_WAYS[state.suit_approach_way]
 local stalled = approach_stalled(ctx, way)
 if stalled then
  if job.distance <= M.SUIT_REACH then
   state.suit_leak_stop = true
   return nil
  end
  state.suit_approach_way = state.suit_approach_way + 1
  state.suit_approach_count = 1
  state.suit_approach_best = job.distance
  state.suit_approach_stuck = 0
  local next_way = M.SUIT_LEAK_WAYS[state.suit_approach_way]
  if next_way == 'station' and not leak_destination(ctx, job, next_way) then
   state.suit_approach_way = state.suit_approach_way + 1    -- a leak on no station: the taps next
  end
  if state.suit_approach_way > #M.SUIT_LEAK_WAYS then
   halt(ctx)
   return fail(ctx, 'leak_far ' .. way .. '=' .. stalled .. ' distance=' .. math.floor(job.distance))
  end
  way = M.SUIT_LEAK_WAYS[state.suit_approach_way]
 end
 local after = stalled and ' after=' .. stalled or ''
 local distance = ' distance=' .. math.floor(job.distance)
 if way == 'taps' then
  ctx.guns(false)
  return 'park leak_taps ' .. ctx.close_in(ctx.target_lua, job.distance) .. distance .. after
 end
 local destination = leak_destination(ctx, job, way)
 local digits = ctx.plain(destination)
 if state.suit_approach_count == 1 or state.suit_autopilot ~= digits then
  state.suit_autopilot = digits
  ctx.env.StartAutoPilot(ctx.lua_id(destination))
 end
 return 'park autopilot ' .. way .. '=' .. digits .. distance .. after
end

function STAGES.park(ctx)
 local state = ctx.state
 local job = ctx.suit_job
 state.suit_count = state.suit_count + 1
 ctx.guns(false)
 if ctx.suit_in or ctx.suit_walking then
  enter(state, ctx.suit_in and 'equip' or 'out')
  state.suit_trip = true
  return 'park out_already'
 end
 if not job or not job.reach then
  M.suit_end(ctx)
  return 'park ended'
 end
 state.suit_job = job
 local far_leak = job.class == 'signalleak' and job.distance > M.SUIT_TAKE_RANGE
 if far_leak and not state.suit_leak_stop then
  local words = park_far_leak(ctx, job)
  if words then
   return words
  end
 end
 -- only a satellite in open space is closed in on; a station, a dock or a module is the suit's flight from here
 local satellite = job.class == 'satellite'
 local parking = satellite and ctx.kind == 'object' and state.suit_count <= M.SUIT_PARK_READINGS
 if parking and job.distance > job.park_range then
  return 'park ' .. ctx.close_in(ctx.target_lua, job.distance)
 end
 local taps = state.taps or 0
 if taps > 0 then
  ctx.tap(M.BOT_KEY_DECELERATE)        -- the taps wound back, as the fight's brake does
  state.taps = taps - 1
  return 'park brake taps=' .. state.taps
 end
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  state.follow = nil
 end
 key(ctx, M.SUIT_ACTION_STOP)
 enter(state, 'settle')
 return 'park stop distance=' .. math.floor(job.distance)
end

function STAGES.settle(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 if state.suit_count < M.SUIT_SETTLE_READINGS then
  return 'settle'
 end
 enter(state, 'getup')
 return STAGES.getup(ctx)
end

function STAGES.getup(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 if ctx.suit_in then
  enter(state, 'equip')
  return STAGES.equip(ctx)
 end
 if ctx.suit_walking then
  enter(state, 'out')
  return STAGES.out(ctx)
 end
 if not due(state, M.SUIT_GETUP_READINGS) then
  return 'getup wait'
 end
 if state.suit_tries >= M.SUIT_TRIES then
  return fail(ctx, 'getup tries=' .. state.suit_tries)
 end
 state.suit_tries = state.suit_tries + 1
 state.suit_trip = true
 local job = state.suit_job
 local given = job and job.items and M.suit_give(ctx, job.items)
 key(ctx, M.SUIT_ACTION_GET_UP)
 return 'getup try=' .. state.suit_tries .. (given and ' ' .. given or '')
end

function STAGES.out(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 if ctx.suit_in then
  enter(state, 'equip')
  return STAGES.equip(ctx)
 end
 if not ctx.suit_walking then
  if state.suit_count > M.SUIT_RETRY_READINGS then
   enter(state, 'getup')
   return 'out seated_again'
  end
  return 'out wait_walk'
 end
 if not ctx.suit_job then
  enter(state, 'seat')
  return 'out not_wanted'
 end
 if not due(state, M.SUIT_RETRY_READINGS) then
  return 'out wait'
 end
 if state.suit_tries >= M.SUIT_TRIES then
  return fail(ctx, 'out tries=' .. state.suit_tries)
 end
 state.suit_tries = state.suit_tries + 1
 local ok, target, zone = pcall(ctx.tools.suit_target)
 if not ok then
  return 'out error=' .. ctx.word(target)
 end
 local called, why = pcall(ctx.C.TransportPlayerToTarget, target)
 if not called then
  return 'out error=' .. ctx.word(why)
 end
 return 'out zone=' .. tostring(zone) .. ' try=' .. state.suit_tries
end

-- In the suit without a job: a few readings for the plot's next step, then home (after a repair at once: its mission
-- ends soon after the last one). A "Use Spacesuit" step that stays although the player is in the suit is marked
-- failed then, so that the bot does not leave and come back for it again.
local function linger(ctx, job)
 local state = ctx.state
 ctx.guns(false)
 state.suit_idle = (state.suit_idle or 0) + 1
 local done = state.suit_job
 local readings = M.SUIT_LINGER_READINGS
 if done and done.kind == 'repair' then
  readings = M.SUIT_LINGER_REPAIR
 end
 if state.suit_idle < readings then
  return 'linger idle=' .. state.suit_idle
 end
 if job and job.kind == 'out' then
  state.suit_failed = state.suit_failed or {}
  state.suit_failed['out:out'] = true
 end
 enter(state, 'home')
 return 'linger over'
end

-- The tool of a job: the weapon group, the launcher's bombs, the scan mode. Returns the row words, or nil and why.
local function equip_tool(ctx, job, suit, by_key)
 if job.kind == 'repair' then
  local weapon, words = M.suit_select(ctx, suit, M.SUIT_REPAIR_MACRO, by_key)
  if not weapon then
   return nil, words
  end
  return words
 end
 if job.kind == 'emp' or job.kind == 'limpet' then
  local launcher, words = M.suit_select(ctx, suit, M.SUIT_LAUNCHER_MACRO, by_key)
  if not launcher then
   return nil, words
  end
  local ammo = M.SUIT_AMMO[ctx.state.suit_ammo or job.kind]
  return words .. ' ' .. M.suit_ammo(ctx, launcher, ammo, by_key)
 end
 if job.kind == 'scan' and not ctx.state.suit_scan then
  ctx.state.suit_scan = true
  ctx.C.StartPlayerActivity('scan')
  return 'scan_on'
 end
 return ''
end

-- A tool the suit lacks (a suit made before the job's items were given, e.g. out for a "Use Spacesuit" step and then
-- the plot's EMP launch): the job's items given, home, and out again, once per job and mission (X4 makes slot 1's suit
-- from the inventory). Returns the row words, or nil when that was tried already (the job is then given up).
local function regear(ctx, job, why)
 local state = ctx.state
 local missing = tostring(why):find('^no_weapon') ~= nil
 if not (job.items and missing) then
  return nil
 end
 state.suit_regeared = state.suit_regeared or {}
 local name = job.kind .. ':' .. tostring(job.target_id)
 if state.suit_regeared[name] then
  return nil
 end
 state.suit_regeared[name] = true
 local given = M.suit_give(ctx, job.items)
 ctx.guns(false)
 enter(state, 'home')
 state.suit_again = true
 return 'regear ' .. tostring(why) .. ' ' .. (given or 'given_before') .. ' home_and_out_again'
end

-- The flight to the job's place in front of its target (the standoff the way chose).
local function fly(ctx, job)
 local state = ctx.state
 local standoff = state.suit_standoff or job.standoff
 M.suit_fly_start(ctx, {target = job.target, standoff = standoff, limit = M.SUIT_FLY_LIMIT})
 return 'fly standoff=' .. math.floor(standoff) .. ' distance=' .. math.floor(job.distance)
end

function STAGES.equip(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 if not ctx.suit_in then
  enter(state, ctx.suit_walking and 'seat' or 'park')
  return 'equip no_suit'
 end
 local job = ctx.suit_job
 if not job then
  return linger(ctx)
 end
 state.suit_idle = 0
 state.suit_job = job
 state.suit_best = nil
 state.suit_stuck = 0
 state.suit_reflies = 0
 local words = {'equip', job.kind}
 local off = job.kind == 'repair' and scan_off(ctx)
 if off then
  words[#words + 1] = off
 end
 if job.target and state.suit_targeted ~= job.target_id then
  state.suit_targeted = job.target_id
  ctx.C.SetSofttarget(job.target, '')
  words[#words + 1] = 'target=' .. job.target_id
 end
 local suit = M.suit_of_player(ctx.C)
 local tool, why = equip_tool(ctx, job, suit, state.suit_way == 2)
 if not tool then
  local again = regear(ctx, job, why)
  if again then
   return again
  end
  return fail(ctx, job.kind .. ' ' .. tostring(why))
 end
 if tool ~= '' then
  words[#words + 1] = tool
 end
 enter(state, 'work')
 if job.target and job.kind ~= 'trigger' then
  words[#words + 1] = fly(ctx, job)
 end
 return table.concat(words, ' ')
end

-- How far the job has come: the target's hull for a repair (when it has one), else the objective's progress. The
-- second answer names it; the third is the readings without progress before the next way.
local function progress_of(ctx, job)
 if job.kind == 'repair' then
  local ok, hull = pcall(ctx.env.GetComponentData, ctx.lua_id(job.target), 'hullpercent')
  if ok and tonumber(hull) then
   return tonumber(hull), 'hull', M.BOT_TRY_READINGS
  end
 end
 local patience = M.SUIT_SLOW_READINGS
 if job.kind == 'emp' or job.kind == 'limpet' then
  patience = M.BOT_TRY_READINGS        -- bomb presses: each one is a try
 end
 return ctx.current or 0, 'progress', patience
end

-- The next way of a job that does not move: 2 the group key, 3 half the standoff, 4 (bombs) the other bomb type,
-- then the first again (the menu's group, the job's standoff).
local function next_way(ctx, job)
 local state = ctx.state
 state.suit_way = state.suit_way % M.SUIT_WAYS + 1
 ctx.guns(false)
 state.suit_pulse = nil
 local way = state.suit_way
 if way == 3 then
  state.suit_standoff = math.max(M.SUIT_MIN_STANDOFF, job.standoff / 2)
 elseif way == 4 and (job.kind == 'emp' or job.kind == 'limpet') then
  state.suit_ammo = (state.suit_ammo or job.kind) == 'emp' and 'limpet' or 'emp'
 elseif way == 1 then
  state.suit_standoff = nil
  state.suit_ammo = nil
 end
 enter(state, 'equip')
 return 'next way=' .. way
end

-- No progress for the job's patience (M.BOT_TRY_READINGS readings while a hull or a count tells, more where only the
-- objective's end does): the next way. Returns the row words, or nil and the way's words.
local function feedback(ctx, job)
 local state = ctx.state
 local value, name, patience = progress_of(ctx, job)
 if state.suit_best == nil or value > state.suit_best then
  state.suit_best = value
  state.suit_stuck = 0
 else
  state.suit_stuck = state.suit_stuck + 1
 end
 if state.suit_stuck >= patience then
  return nil, name .. '=' .. value .. ' ' .. next_way(ctx, job)
 end
 return name .. '=' .. value .. ' way=' .. state.suit_way
end

function WORKS.repair(ctx, job)
 ctx.guns(true)
 local words, changed = feedback(ctx, job)
 if words then
  return 'repair fire ' .. words
 end
 return 'repair ' .. changed
end

-- One bomb per press: the trigger pressed at one reading and let go at the next.
local function bomb(ctx, job)
 local state = ctx.state
 if state.suit_pulse then
  state.suit_pulse = nil
  ctx.guns(false)
  return job.kind .. ' release'
 end
 local words, changed = feedback(ctx, job)
 if not words then
  return job.kind .. ' ' .. changed
 end
 state.suit_pulse = true
 ctx.guns(true)
 return job.kind .. ' launch ' .. words
end
WORKS.emp = bomb
WORKS.limpet = bomb

-- The secondary trigger pressed at one reading and let go at the next (the stock hint: a spacesuit bomb is detonated
-- with the secondary weapon's fire; the record's scripted secondary trigger, as the script op missile holds it).
function WORKS.trigger(ctx, job)
 local state = ctx.state
 local hold = ctx.tools.gate.ui_replay_missile_hold
 if not hold then
  return 'trigger no_secondary'
 end
 if state.suit_pulse then
  state.suit_pulse = nil
  hold(0)
  return 'trigger release'
 end
 state.suit_pulse = true
 hold(1)
 return 'trigger press'
end

-- Next to a data leak in scan mode; at the second way also the scan's start, as the bot's scan rule starts it.
function WORKS.scan(ctx, job)
 local state = ctx.state
 local start = ''
 local scan_start = ctx.tools.gate.scan_start
 if state.suit_way == 2 and scan_start and state.suit_scan_started ~= job.target_id then
  state.suit_scan_started = job.target_id
  start = ' scan_start=' .. tostring(scan_start())
 end
 local words, changed = feedback(ctx, job)
 if words then
  return 'scan hold ' .. words .. start
 end
 return 'scan ' .. changed
end

function WORKS.look(ctx, job)
 local words, changed = feedback(ctx, job)
 if words then
  return 'look hold ' .. words
 end
 return 'look ' .. changed
end

function WORKS.out(ctx, job)
 return linger(ctx, job)
end

-- A suit off its place (the flight ended short, or it drifted) flies back first; after M.SUIT_REFLIES flights back that
-- did not arrive it works from where it is (until the next way or target flies it again).
local function drifted(ctx, job)
 local state = ctx.state
 if not job.target or (state.suit_reflies or 0) >= M.SUIT_REFLIES then
  return false
 end
 local suit = M.suit_of_player(ctx.C)
 local delta = suit and M.suit_delta(ctx.C, suit, job.target)
 if not delta then
  return false
 end
 local standoff = state.suit_standoff or job.standoff
 local side = math.abs(delta.right) > M.SUIT_DRIFT_SIDE or math.abs(delta.up) > M.SUIT_DRIFT_SIDE
 return side or math.abs(delta.ahead - standoff) > M.SUIT_DRIFT_AHEAD
end

function STAGES.work(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 local flown = state.suit_flight and state.suit_flight.result
 state.suit_flight = nil
 if not ctx.suit_in then
  enter(state, ctx.suit_walking and 'seat' or 'park')
  return 'work no_suit'
 end
 local job = ctx.suit_job
 local current = state.suit_job
 if not job then
  return linger(ctx)
 end
 if not current or job.kind ~= current.kind or job.target_id ~= current.target_id then
  if job.reach then
   enter(state, 'equip')
   return 'work next ' .. STAGES.equip(ctx)
  end
  enter(state, 'home')
  return 'work far distance=' .. math.floor(job.distance)
 end
 if job.kind == 'out' then
  return WORKS.out(ctx, job)          -- in the suit already: wait for the step's end (its idle count goes on)
 end
 state.suit_idle = 0
 if flown == 'arrived' then
  state.suit_reflies = 0
 end
 if job.kind ~= 'trigger' and drifted(ctx, job) then
  state.suit_reflies = (state.suit_reflies or 0) + 1
  if job.kind ~= 'repair' then
   ctx.guns(false)
   state.suit_pulse = nil
  end
  return 'work back ' .. fly(ctx, job) .. (flown and ' flown=' .. flown or '')
 end
 return WORKS[job.kind](ctx, job)
end

-- No way home (no ship the suit left: a suit this bot did not make), or M.SUIT_TRIES flights home that did not take
-- the player in: the trip ends, so that the other rules get the readings back, and the suit is not taken again as one
-- left out until the player is out of it.
local function home_given_up(ctx, why)
 local state = ctx.state
 ctx.guns(false)
 state.suit_home_given_up = true
 M.suit_end(ctx)
 return 'home given_up ' .. why
end

function STAGES.home(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 ctx.guns(false)
 local off = scan_off(ctx)
 local flown = state.suit_flight and state.suit_flight.result
 state.suit_flight = nil
 local flown_words = flown and ' flown=' .. flown or ''
 if not ctx.suit_in then
  if state.suit_again then
   -- aboard for the job's items: out again, the new suit made from the inventory
   state.suit_again = nil
   state.suit_trip = true
   enter(state, ctx.suit_walking and 'out' or 'getup')
   return 'home aboard out_again' .. flown_words
  end
  enter(state, 'seat')
  return 'home aboard' .. flown_words
 end
 local job = ctx.suit_job
 local back = job and job.reach and job.kind ~= 'out' and not failed(state, job)
 if back and not state.suit_again then
  enter(state, 'equip')
  return 'home back_to ' .. STAGES.equip(ctx)
 end
 if state.suit_tries >= M.SUIT_TRIES then
  return home_given_up(ctx, 'tries=' .. state.suit_tries .. flown_words)
 end
 state.suit_tries = state.suit_tries + 1
 local ok, home = pcall(ctx.tools.home_id)
 if not ok or not home or tonumber(home) == 0 then
  return home_given_up(ctx, 'no_ship')
 end
 local granted = ctx.C.RequestDockAt(home, false)
 M.suit_fly_start(ctx, {target = home, standoff = 0, limit = M.SUIT_HOME_LIMIT, home = true})
 return 'home dock ' .. ctx.plain(home) .. '=' .. tostring(granted) .. ' try=' .. state.suit_tries ..
  (off and ' ' .. off or '') .. flown_words
end

-- The ship slot 1 walks in (digits): its container when that is a ship, else the ship the suit left.
local function walking_ship(ctx)
 local ok, container = pcall(ctx.C.GetPlayerContainerID)
 if ok and tonumber(container) ~= 0 then
  local ok_class, is_ship = pcall(ctx.C.IsComponentClass, container, 'ship')
  if ok_class and is_ship then
   return ctx.plain(container)
  end
 end
 local ok_home, home = pcall(ctx.tools.home_id)
 if ok_home and home and tonumber(home) ~= 0 then
  return ctx.plain(home)
 end
 return nil
end

-- Aboard and walking, any slot: the interact menu's seat action (M.suit_seat_menu), again after
-- M.SUIT_SEAT_WAIT_READINGS readings while the player is still on foot (a ship's NPC pilot in the chair leaves at the
-- first click); with no seat found that way, a look for the seat and its click (M.suit_seat_look), where a click that
-- leaves the player on foot passes that connection over at the next look; M.SUIT_TRIES tries.
local function seat_by_look(ctx)
 local state = ctx.state
 local look = state.suit_seat_look
 state.suit_seat_passed = state.suit_seat_passed or {}
 if look and look.result == 'clicked' and look.seat then
  state.suit_seat_look = nil
  state.suit_seat_clicked = state.suit_count
  state.suit_seat_passed[look.seat.connection] = true
 elseif look then
  state.suit_seat_look = nil
 end
 local clicked = state.suit_seat_clicked
 if clicked and state.suit_count - clicked < M.SUIT_SEAT_WAIT_READINGS then
  return 'seat wait_sit'
 end
 state.suit_seat_clicked = nil
 if state.suit_tries >= M.SUIT_TRIES then
  M.suit_end(ctx)
  return 'seat not_found stays_on_foot tries=' .. M.SUIT_TRIES
 end
 local ship = walking_ship(ctx)
 if not ship then
  M.suit_end(ctx)
  return 'seat no_ship stays_on_foot'
 end
 state.suit_tries = state.suit_tries + 1
 local seat = M.suit_seat_menu(ctx, ship)
 if seat then
  state.suit_seat_clicked = state.suit_count
  return 'seat menu ship=' .. ship .. ' connection=' .. tostring(seat.connection) .. ' try=' .. state.suit_tries
 end
 M.suit_seat_start(ctx, ship, state.suit_seat_passed)
 return 'seat look ship=' .. ship .. ' try=' .. state.suit_tries
end

function STAGES.seat(ctx)
 local state = ctx.state
 state.suit_count = state.suit_count + 1
 if ctx.suit_in then
  enter(state, 'home')
  return 'seat in_suit'
 end
 if not ctx.suit_walking then
  local how = state.suit_seat_clicked and ' by_click' or ''
  M.suit_end(ctx)
  return 'seated' .. how
 end
 return seat_by_look(ctx)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

-- Whether the way home is known (the probe's tools.home_id: the ship the suit left).
local function home_known(ctx)
 if not ctx.tools.home_id then
  return false
 end
 local ok, home = pcall(ctx.tools.home_id)
 return ok and home ~= nil and tonumber(home) ~= 0
end

-- Whether the objective's target object is near the suit (another rule's suit work may be about it).
local function object_near_suit(ctx)
 if ctx.kind ~= 'object' then
  return false
 end
 return ctx.distance ~= nil and ctx.distance >= 0 and ctx.distance <= M.SUIT_REACH
end

-- Per mission: what failed is forgotten when the mission changes (a trip under way goes on).
local function mission_check(ctx)
 local state = ctx.state
 local mission = ctx.mission and ctx.mission.id
 if state.suit_mission ~= mission then
  state.suit_mission = mission
  state.suit_failed = {}
  state.suit_regeared = {}
 end
end

-- The field of another rule's suit trip under way (M.SUIT_OTHER_TRIPS; rule claim also names its way), or nil.
function M.suit_other_trip(state)
 for _, field in ipairs(M.SUIT_OTHER_TRIPS) do
  if state[field] ~= nil then
   return field
  end
 end
 if state.claim_way == 'suit' then
  return 'claim_way'
 end
 return nil
end

-- A suit left out (by an earlier bot, or by a step that put the player into it) with nothing for it here: no job in
-- reach, a known way home, no objective object near the suit, no other rule's trip under way, and not one this bot
-- already failed to bring home.
local function left_out(ctx)
 local state = ctx.state
 local job = ctx.suit_job
 if ctx.suit_in ~= true then
  state.suit_home_given_up = nil      -- out of the suit: a later suit is a new one
  return false
 end
 if state.suit_home_given_up or M.suit_other_trip(state) then
  return false
 end
 local idle = not job or not job.reach
 return idle and home_known(ctx) and not object_near_suit(ctx)
end

M.rule{name = 'suit', order = M.SUIT_ORDER,
 when = function(ctx)
  local state = ctx.state
  if not state then
   return false            -- not a reading of the bot (a reading always carries the bot's state)
  end
  mission_check(ctx)
  if state.suit_stage then
   return true
  end
  local job = ctx.suit_job
  if job and job.reach and not failed(state, job) then
   return true
  end
  return left_out(ctx)
 end,
 act = function(ctx)
  if not ctx.state.suit_stage then
   begin(ctx)
  end
  return 'suit ' .. STAGES[ctx.state.suit_stage](ctx)
 end}
