-- The claim (rules of the mission bot, tools/dev/native_gate_mission_bot.lua): an abandoned ship to make the player's,
-- and the claim objective whose target is another faction's ship to get aboard (its control room).
--
-- Rule claim (order 93): the objective is a claim (ctx.objective_type in M.BOT_CLAIM_OBJECTIVES: X4's action id of the
-- active objective, 'claim' or 'secure') and its target is a ship X4 lets the player claim (GetComponentData
-- 'canbeclaimed', not defending against a boarding, not a spacesuit), or the bot is in the middle of a claim in its
-- spacesuit. Any other objective type on a claimable ship (a plot's destroy, scan, escort, repair on an ownerless ship:
-- story_yaki's scout, story_criminal Ch5) is left to the other rules. A person
-- claims such a ship in one of two ways, and so does the bot, the next way when one does not make the ship the player's:
--   marines  the interact menu's "Claim" with the player's own ship as the one selected ship (menu_interactmenu's
--            entry 'claim': the selected ship has marines aboard, is not docked and has the target within its own
--            radar range; then ClaimShip(ship, target), and a marine flies over in a pod). The bot undocks first
--            (UndockPlayerShip), and flies by autopilot (StartAutoPilot, the map's "Autopilot") until the target is
--            within the ship's radar range. A ship with no marines gets them from the test fixture MD Marines (the
--            stand-in for marines a person hires with credits); still none after M.BOT_TRY_READINGS readings (no crew
--            room in a small ship): the suit.
--   suit     in person: the player gets up from the pilot seat (GetUp, the docked menu's "Get Up" and the stand-up
--            key), leaves the ship in the spacesuit (the transporter menu's "Use Spacesuit": TransportPlayerToTarget
--            with the ship's zone), flies the suit within M.BOT_CLAIM_SUIT_NEAR of the target by its flight keys
--            (K.suit_fly, the proven flight of the op suit_home, here to the target; near it the throttle is tapped
--            back to zero before the keys are let go, so the suit stops there) and claims it from the suit
--            (ClaimShip with the suit as the one selected ship, the same menu entry). Then the suit flies home to the
--            ship it left (K.suit_fly with its RequestDockAt), claimed or not. Left on foot in the ship after the
--            suit docked: the sit-down (GetUp while walking), at most M.BOT_CLAIM_TRIES times.
-- After a ClaimShip the bot waits M.BOT_CLAIM_WAIT ticks for the owner to turn 'player' (the pod took 18 s in the
-- action test of 19 Nov) before it claims again; after M.BOT_CLAIM_TRIES claims the next way.
-- Order 93: before the passenger (94), the rules of their own at 95 and the hold (98): a claim's suit trip, once under
-- way, answers every reading until the player is home, whatever another mission's objective says meanwhile.
--
-- Rule claim_aboard (order 96): a claim objective (ctx.objective_type 'claim') whose target is a ship's control room
-- (story_hyperion Ch2_3 and story_unbihexium: "claim" the reward ship, done when the player entity's object becomes
-- that ship): undocking first when the ship is docked elsewhere (UndockPlayerShip: K.dock_fly ends at once while the
-- ship is docked anywhere), docking at the ship (ctx.start_docking, the bot's proven docking flight), then getting up
-- there (GetUp, the docked menu's button), so that the player walks aboard it. "Docked at the ship" is read from the
-- world (docked, and the ship that holds the player's ship, GetContextByClass 'ship', is the claimed one), not from
-- the bot's docked_at alone. A docking that fails M.BOT_CLAIM_TRIES times, and a walk that leaves the objective where
-- it was for M.BOT_CLAIM_WALK_READINGS readings, give the room up (claim_aboard_given_up): the other rules answer.
--
-- Orders: after hunt (90: a fight without a target object, never an ownerless ship) and before place (100), undock
-- (200), approach (300) and fight (400): the claim flies its own approach to the claimer's radar range (not to the
-- 1.5 km of approach), undocks by itself, an ownerless claimable ship is never shot, and a suit claim in progress (on
-- foot, kind 'none') must keep the answer. Both rules take only claim objectives, so the objective-keyed rules after
-- them (scan, escort, repair, ...) are not shadowed.
--
-- Not yet: a claim without a mission (the Timelines abandoned ships, the Cypher): the bot asks no rule while it has
-- no mission. M.claim_find (the nearest claimable ownerless ship in the player's sector) is there for it. The rule
-- takes such a reading (ctx.mission nil) only for a mission under test that is one of M.BOT_CLAIM_MISSIONLESS
-- (ctx.mission_under_test, a field the sweep's plan would give the bot) or when M.BOT_CLAIM_WITHOUT_MISSION is set,
-- so that mission-less readings of other runs never fly to an ownerless ship and claim it.
--
-- Rows: action=claim_... (what was done: claim marines cheat, claim approach, claim marines ClaimShip=true try=1,
-- claim wait owner=..., claim suit getup, claim suit out, claim suit fly, claim suit ClaimShip, claim suit home,
-- claim suit sitdown, claim aboard undock, claim aboard dock ..., claim aboard getup, claim aboard ... given_up) and
-- the suit flight's rows MT_BOT dock d=right/up/ahead (the bot's per-tick flight slot, which this rule borrows for the
-- suit: it sets the bot's docker, dock_i and dock_station, the one place it writes fields without the claim_ prefix).
-- State (ctx.state): claim_target (digits), claim_way, claim_phase, claim_tries and the other claim_* fields.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { UniverseID component; const char* connection; } UIComponentSlot;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'bool ClaimShip(UniverseID shipid, UniverseID shiptobeclaimedid);',
  'bool GetUp(void);',
  'void TransportPlayerToTarget(UIComponentSlot target);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'float GetDistanceBetween(UniverseID component1id, UniverseID component2id);',
  'UniverseID GetPlayerOccupiedShipID(void);',
  'bool IsComponentClass(UniverseID componentid, const char* classname);',
  'bool IsAutoPilotActive(void);',
  'const char* UndockPlayerShip(bool checkonly);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_CLAIM_MARINES=2           -- marines the fixture puts on the claimer when it has none
M.BOT_CLAIM_WAIT=2700           -- ticks (90 s) after a ClaimShip before the next claim
M.BOT_CLAIM_TRIES=2             -- claims of one way before the next way
M.BOT_CLAIM_SUIT_NEAR=150       -- metres: near enough for a claim from the spacesuit
M.BOT_CLAIM_SUIT_LIMIT=3600     -- ticks one suit flight may take (2 minutes)
M.BOT_CLAIM_FLIGHTS=3           -- suit flights to the target (or home) before the bot gives up on it
M.BOT_CLAIM_FIND_RANGE=60000    -- metres: a claimable ship farther than this in the sector is not looked for
M.BOT_CLAIM_WALK_READINGS=6     -- readings on foot aboard with the objective unchanged before claim_aboard gives up
-- X4's objective action ids of a claim (GetActiveObjectiveType): objective.claim, and objective.secure (story_split
-- Ch2 on the ownerless capturable $SalvageShip)
M.BOT_CLAIM_OBJECTIVES={claim=true,secure=true}
-- The claim without a mission: only for these missions under test (ctx.mission_under_test), or everywhere when set
M.BOT_CLAIM_MISSIONLESS={['plot:story_research_abandoned_ships']=true,['plot:story_research_cypher']=true}
M.BOT_CLAIM_WITHOUT_MISSION=false
M.BOT_CLAIM_FLIGHT_KEYS={6,7,8,9,13,14}   -- the suit flight's keys (strafe 6..9, throttle 13 up, 14 down)
-- the phases of the suit way, in which the player is out of its seat (the rule keeps the answer through them)
M.BOT_CLAIM_SUIT_PHASES={getup=true,out=true,fly=true,claim=true,home=true,homing=true}

-- ---------------------------------------------------------------------------------------------------------------------
-- Readings (read only).

-- Whether X4 lets the player claim this object (a UniverseID): a ship, not a spacesuit, claimable, not defending
-- against a boarding (the interact menu's conditions for its 'claim' entry).
function M.claim_can(ctx,id)
 if tonumber(id)==0 then
  return false
 end
 if not ctx.C.IsComponentClass(id,'ship') or ctx.C.IsComponentClass(id,'spacesuit') then
  return false
 end
 local ok,claimable,defending=pcall(ctx.env.GetComponentData,ctx.lua_id(id),'canbeclaimed',
  'isdefendingfromboardingoperation')
 return ok and claimable==true and not defending
end

-- The owner's faction ID of a ship (its digits), '?' when it cannot be read.
local function owner_of(ctx,digits)
 local ok,owner=pcall(ctx.env.GetComponentData,ctx.lua_id(digits),'owner')
 if ok and owner~=nil then
  return tostring(owner)
 end
 return '?'
end

-- Metres between two objects (UniverseIDs) in one sector; nil when they are in different sectors.
local function gap(ctx,from,to)
 local ok,from_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(from),'sectorid')
 local ok2,to_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(to),'sectorid')
 if not (ok and ok2) or tostring(from_sector)~=tostring(to_sector) then
  return nil
 end
 return tonumber(ctx.C.GetDistanceBetween(from,to))
end

-- The nearest claimable ownerless ship in the player's sector within M.BOT_CLAIM_FIND_RANGE: {id, lua, digits,
-- distance}, or nil (for a claim without a mission objective).
function M.claim_find(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return nil
 end
 local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,'ownerless',sector)
 if not found or type(objects)~='table' then
  return nil
 end
 local best
 for _,object in ipairs(objects) do
  local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
  local id=ctx.u64(digits)
  if M.claim_can(ctx,id) then
   local distance=tonumber(ctx.C.GetDistanceBetween(ctx.ship,id))
   if distance and distance>=0 and distance<=M.BOT_CLAIM_FIND_RANGE and (not best or distance<best.distance) then
    best={id=id,lua=object,digits=digits,distance=distance}
   end
  end
 end
 return best
end

-- The player's occupied ship (UniverseID, 0 on foot) and whether it is a spacesuit.
local function occupied(ctx)
 local id=ctx.C.GetPlayerOccupiedShipID()
 local suit=tonumber(id)~=0 and ctx.C.IsComponentClass(id,'spacesuit')
 return id,suit and true or false
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The ways.

-- A fresh claim of the ship of these digits: the marine way first.
local function begin(state,digits)
 state.claim_target=digits
 state.claim_way='marines'
 state.claim_phase=nil
 state.claim_tries=0
 state.claim_sent_tick=nil
 state.claim_marines_given=false
 state.claim_marines_readings=0
 state.claim_approach=nil
 state.claim_flights=0
 state.claim_getups=0
 state.claim_step_reading=nil
 state.claim_homing_readings=0
 state.claim_sitdowns=0
end

-- The suit flight's held keys let go, and the bot's flight slot freed when the flight in it is the claim's: for a
-- flight that is replaced or given up (B.stop does not know the suit's keys).
local function release_flight(ctx)
 local state=ctx.state
 local flight=state.claim_flight
 if not flight then
  return
 end
 for _,id in ipairs(M.BOT_CLAIM_FLIGHT_KEYS) do
  if (flight.held[id] or 0)==1 then
   flight.held[id]=0
   ctx.tools.gate.pilot_stock_inject('state',id,0)
  end
 end
 if state.docker==flight then
  state.docker=nil
 end
 flight.done=true
end

-- The way after this one, with the reason in the action text.
local function next_way(ctx,why)
 local state=ctx.state
 if state.claim_way=='marines' then
  state.claim_way='suit'
  state.claim_phase='getup'
  state.claim_tries=0
  state.claim_sent_tick=nil
  return 'claim '..why..' next=suit'
 end
 state.claim_given_up=state.claim_given_up or {}
 state.claim_given_up[state.claim_target]=true
 state.claim_way='given_up'
 release_flight(ctx)
 if state.claim_left then
  state.claim_phase='home'
  state.claim_flights=0
  return 'claim '..why..' given_up home'
 end
 state.claim_phase=nil
 return 'claim '..why..' given_up'
end

-- A ClaimShip sent: wait for the owner. Returns the action text while it waits, nil when the next claim is due.
local function wait_for_owner(ctx,way)
 local state=ctx.state
 if not state.claim_sent_tick then
  return nil
 end
 local owner=owner_of(ctx,state.claim_target)
 if (ctx.tick or 0)-state.claim_sent_tick<M.BOT_CLAIM_WAIT then
  return 'claim '..way..' wait owner='..owner
 end
 state.claim_sent_tick=nil
 return nil
end

-- One ClaimShip, as the interact menu's "Claim" calls it (the claimer is the one selected ship).
local function claim_from(ctx,claimer,way,distance)
 local state=ctx.state
 state.claim_tries=state.claim_tries+1
 state.claim_sent_tick=ctx.tick or 0
 local answer=ctx.C.ClaimShip(claimer,ctx.u64(state.claim_target))
 return 'claim '..way..' ClaimShip='..tostring(answer)..' try='..state.claim_tries..' distance='..math.floor(distance)
end

-- The marine way: the player's own ship claims, with marines of its own or of the fixture.
local function by_marines(ctx)
 local state=ctx.state
 local waiting=wait_for_owner(ctx,'marines')
 if waiting then
  return waiting
 end
 if state.claim_tries>=M.BOT_CLAIM_TRIES then
  return next_way(ctx,'marines no_owner_change')
 end
 local ship=ctx.ship
 if ctx.is_docked() then
  local answer=X4LAN_MISSION_BOT.undock(ctx)
  return 'claim undock '..(answer~=nil and ffi.string(answer) or 'nil')
 end
 local ship_lua=ctx.lua_id(ship)
 local ok,marines,range=pcall(ctx.env.GetComponentData,ship_lua,'hasavailablemarines','maxradarrange')
 if not ok or not marines then
  if not state.claim_marines_given then
   state.claim_marines_given=true
   state.claim_marines_readings=0
   ctx.cheat('Marines',{ship=ship_lua,amount=M.BOT_CLAIM_MARINES})
   return 'claim marines cheat amount='..M.BOT_CLAIM_MARINES
  end
  state.claim_marines_readings=state.claim_marines_readings+1
  if state.claim_marines_readings>=M.BOT_TRY_READINGS then
   return next_way(ctx,'marines none_aboard')
  end
  return 'claim marines wait_crew'
 end
 local target=ctx.u64(state.claim_target)
 local distance=gap(ctx,ship,target)
 range=tonumber(range) or 0
 if not distance or distance>range then
  if not ctx.C.IsAutoPilotActive() or state.claim_approach~=state.claim_target then
   state.claim_approach=state.claim_target
   ctx.env.StartAutoPilot(ctx.lua_id(state.claim_target))
  end
  return 'claim approach distance='..(distance and math.floor(distance) or -1)..' range='..math.floor(range)
 end
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 state.claim_approach=nil
 ctx.guns(false)
 return claim_from(ctx,ship,'marines',distance)
end

-- Where the target (or home) is from the suit: {right, up, ahead} in metres in the suit's yaw frame (the frame of the
-- op suit_home's flight); nil and why when the player is in no suit ('no_suit'), the two are in different sectors
-- ('sector'), or the suit is within `near` metres ('near').
local function suit_delta(ctx,digits,near)
 local suit,in_suit=occupied(ctx)
 if not in_suit then
  return nil,'no_suit'
 end
 local goal=ctx.u64(digits)
 local distance=gap(ctx,suit,goal)
 if not distance then
  return nil,'sector'
 end
 if distance<=near then
  return nil,'near'
 end
 local from=ctx.C.GetObjectPositionInSector(suit)
 local to=ctx.C.GetObjectPositionInSector(goal)
 local dx=to.x-from.x
 local dy=to.y-from.y
 local dz=to.z-from.z
 local sine=math.sin(from.yaw)
 local cosine=math.cos(from.yaw)
 return {dx*cosine-dz*sine,dy,dx*sine+dz*cosine}
end

-- A suit flight by the flight keys (K.suit_fly) to these digits, in the bot's per-tick flight slot (state.docker:
-- stepped every tick, the readings wait while it flies). `home`: the flight home, which asks to dock first.
-- X4's throttle is a set point that stays where the keys left it. K.suit_fly counts its throttle key ticks, but lets
-- go of the keys as soon as suit_delta says nil; so while the suit is still in its suit and the count is not zero, the
-- proxy says "here" ({0,0,0}) and K.suit_fly taps the throttle back to zero first (as many ticks of key 14 as it held
-- key 13): the suit stops at the target. A flight that ended at its limit leaves the set point up; the next flight of
-- the same suit starts from that count (claim_flight_suit).
local function suit_flight(ctx,digits,home)
 local state=ctx.state
 local core=X4LAN_UI_REPLAY_CORE
 local near=home and 0 or M.BOT_CLAIM_SUIT_NEAR
 local suit=ctx.plain((occupied(ctx)))
 local carried=0
 local previous=state.claim_flight
 if previous and state.claim_flight_suit==suit then
  carried=previous.throttle or 0
 end
 release_flight(ctx)
 local flight
 local proxy={gate=ctx.tools.gate,C=ctx.C,env=ctx.env}
 proxy.home_id=function()
  return ctx.u64(digits)
 end
 proxy.suit_delta=function()
  local delta,why=suit_delta(ctx,digits,near)
  if delta==nil and why~='no_suit' and flight.throttle~=0 then
   return {0,0,0}           -- brake: the throttle back to zero before the keys are let go
  end
  return delta
 end
 flight=core.suit_fly(proxy,M.BOT_CLAIM_SUIT_LIMIT)
 flight.throttle=carried
 state.claim_flight=flight
 state.claim_flight_suit=suit
 state.docker=flight
 state.dock_i=0
 state.dock_station=nil
 if home then
  return flight.start()
 end
 return 'keys'
end

-- The suit way, phase by phase: get up, out in the suit, fly to the target, claim, fly home.
local suit_phases={}

function suit_phases.getup(ctx,occupied_id,in_suit)
 local state=ctx.state
 if in_suit then
  state.claim_phase='fly'
  return nil
 end
 if tonumber(occupied_id)==0 then
  state.claim_phase='out'
  state.claim_step_reading=nil
  return nil
 end
 state.claim_left=ctx.plain(occupied_id)
 local since=state.claim_step_reading and ctx.readings-state.claim_step_reading or nil
 if since and since<M.BOT_TRY_READINGS then
  return 'claim suit standing'
 end
 if state.claim_getups>=M.BOT_CLAIM_TRIES then
  return next_way(ctx,'suit seated')
 end
 ctx.settle()
 state.claim_getups=state.claim_getups+1
 state.claim_step_reading=ctx.readings
 local stood=ctx.C.GetUp()
 return 'claim suit getup='..tostring(stood)..' try='..state.claim_getups
end

function suit_phases.out(ctx,occupied_id,in_suit)
 local state=ctx.state
 if in_suit then
  state.claim_phase='fly'
  return nil
 end
 if tonumber(occupied_id)~=0 then
  state.claim_phase='getup'
  return nil
 end
 local since=state.claim_step_reading and ctx.readings-state.claim_step_reading or nil
 if since and since<M.BOT_TRY_READINGS then
  return 'claim suit leaving'
 end
 -- the transporter menu's "Use Spacesuit": its target is the zone the ship is in
 local zone=ctx.C.GetContextByClass(ctx.u64(state.claim_left),'zone',false)
 local slot=ffi.new('UIComponentSlot')
 slot.component=zone
 slot.connection=''
 state.claim_step_reading=ctx.readings
 ctx.C.TransportPlayerToTarget(slot)
 return 'claim suit out zone='..ctx.plain(zone)
end

function suit_phases.fly(ctx,occupied_id,in_suit)
 local state=ctx.state
 if not in_suit then
  state.claim_phase='out'
  return nil
 end
 if owner_of(ctx,state.claim_target)=='player' then
  state.claim_phase='home'
  state.claim_flights=0
  return nil
 end
 local distance=gap(ctx,occupied_id,ctx.u64(state.claim_target))
 if distance and distance<=M.BOT_CLAIM_SUIT_NEAR then
  state.claim_phase='claim'
  return nil
 end
 if state.claim_flights>=M.BOT_CLAIM_FLIGHTS then
  return next_way(ctx,'suit unreachable')
 end
 state.claim_flights=state.claim_flights+1
 suit_flight(ctx,state.claim_target,false)
 return 'claim suit fly distance='..(distance and math.floor(distance) or -1)..' flight='..state.claim_flights
end

function suit_phases.claim(ctx,occupied_id,in_suit)
 local state=ctx.state
 if not in_suit then
  state.claim_phase='out'
  return nil
 end
 if owner_of(ctx,state.claim_target)=='player' then
  state.claim_phase='home'
  state.claim_flights=0
  return nil
 end
 local waiting=wait_for_owner(ctx,'suit')
 if waiting then
  return waiting
 end
 local distance=gap(ctx,occupied_id,ctx.u64(state.claim_target))
 if not distance or distance>M.BOT_CLAIM_SUIT_NEAR then
  state.claim_phase='fly'
  return nil
 end
 if state.claim_tries>=M.BOT_CLAIM_TRIES then
  return next_way(ctx,'suit no_owner_change')
 end
 return claim_from(ctx,occupied_id,'suit',distance)
end

function suit_phases.home(ctx,occupied_id,in_suit)
 local state=ctx.state
 if not in_suit then
  state.claim_phase='homing'
  return nil
 end
 if state.claim_flights>=M.BOT_CLAIM_FLIGHTS then
  state.claim_phase=nil
  return 'claim suit home_failed owner='..owner_of(ctx,state.claim_target)
 end
 state.claim_flights=state.claim_flights+1
 state.claim_phase='homing'
 local asked=suit_flight(ctx,state.claim_left,true)
 return 'claim suit home dock='..tostring(asked)..' owner='..owner_of(ctx,state.claim_target)
end

-- Home from the suit but on foot in the ship (X4 took the suit in and left the player standing): after
-- M.BOT_TRY_READINGS readings the sit-down (GetUp while walking: players/on_foot/pilot_foot_slots.h), at most
-- M.BOT_CLAIM_TRIES times, then the claim is over on foot and the other rules answer again.
local function homing_on_foot(ctx)
 local state=ctx.state
 state.claim_homing_readings=state.claim_homing_readings+1
 if state.claim_homing_readings<M.BOT_TRY_READINGS then
  return 'claim suit homing on_foot readings='..state.claim_homing_readings
 end
 if state.claim_sitdowns>=M.BOT_CLAIM_TRIES then
  state.claim_phase=nil
  return 'claim suit homing on_foot sitdown_failed given_up owner='..owner_of(ctx,state.claim_target)
 end
 state.claim_sitdowns=state.claim_sitdowns+1
 state.claim_homing_readings=0
 local sat=ctx.C.GetUp()
 return 'claim suit sitdown='..tostring(sat)..' try='..state.claim_sitdowns
end

function suit_phases.homing(ctx,occupied_id,in_suit)
 local state=ctx.state
 if in_suit then
  state.claim_phase='home'      -- the flight ended and the suit is still out: fly home again
  return nil
 end
 release_flight(ctx)
 if tonumber(occupied_id)==0 then
  return homing_on_foot(ctx)
 end
 state.claim_phase=nil
 state.claim_done=state.claim_target
 return 'claim suit back ship='..ctx.plain(occupied_id)..' owner='..owner_of(ctx,state.claim_target)
end

local function by_suit(ctx)
 local state=ctx.state
 local occupied_id,in_suit=occupied(ctx)
 state.claim_phase=state.claim_phase or 'getup'
 -- a phase that moves on answers nil, and the next phase is asked in the same reading (at most once each)
 for _=1,8 do
  local phase=state.claim_phase
  if not phase then
   return 'claim suit done'
  end
  local action=suit_phases[phase](ctx,occupied_id,in_suit)
  if action then
   return action
  end
 end
 return 'claim suit phase='..tostring(state.claim_phase)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rules.

-- Whether a reading without a mission may look for an ownerless ship to claim: only for the plots without a mission
-- object that are claims (M.BOT_CLAIM_MISSIONLESS, named by the sweep as the mission under test), or when the setting
-- M.BOT_CLAIM_WITHOUT_MISSION is on; never in the mission-less readings of other runs.
local function claim_without_mission(ctx)
 if M.BOT_CLAIM_WITHOUT_MISSION==true then
  return true
 end
 return M.BOT_CLAIM_MISSIONLESS[ctx.mission_under_test or '']==true
end

M.rule{name='claim',order=93,
 when=function(ctx)
  local state=ctx.state
  if not state then
   return false           -- a ctx that is no reading's (the module's own tests)
  end
  if state.claim_target and M.BOT_CLAIM_SUIT_PHASES[state.claim_phase or ''] then
   return true            -- out of the seat for a claim: the claim answers until the player is home
  end
  local given_up=state.claim_given_up or {}
  if ctx.mission~=nil then
   -- a mission's objective: only a claim (X4's objective type), never a destroy, scan, escort ... on a claimable ship
   if not M.BOT_CLAIM_OBJECTIVES[ctx.objective_type or ''] then
    return false
   end
   if ctx.kind=='object' and ctx.class=='ship' and not given_up[ctx.target_id] and M.claim_can(ctx,ctx.target) then
    state.claim_pick=ctx.target_id
    return true
   end
   return false
  end
  if ctx.has_ship and claim_without_mission(ctx) then
   local found=M.claim_find(ctx)
   if found and not given_up[found.digits] then
    state.claim_pick=found.digits
    return true
   end
  end
  return false
 end,
 act=function(ctx)
  local state=ctx.state
  local continuing=state.claim_target and M.BOT_CLAIM_SUIT_PHASES[state.claim_phase or '']
  if not continuing and state.claim_target~=state.claim_pick then
   begin(state,state.claim_pick)
  end
  if state.claim_way=='marines' then
   local _,in_suit=occupied(ctx)
   if in_suit then
    -- in a suit already (the player came out by itself): the suit way
    state.claim_way='suit'
    state.claim_phase='fly'
   else
    return by_marines(ctx)
   end
  end
  return by_suit(ctx)
 end}

-- The control room of a ship (a claim objective's target), and that ship's digits; nil when it is not one.
local function claimed_room_ship(ctx)
 if ctx.target==nil or tonumber(ctx.target)==0 then
  return nil
 end
 if not ctx.C.IsComponentClass(ctx.target,'controlroom') then
  return nil
 end
 local ship=ctx.C.GetContextByClass(ctx.target,'ship',false)
 if tonumber(ship)==0 then
  return nil
 end
 return ctx.plain(ship)
end

-- Whether the player's ship is docked at the claimed ship, read from the world: docked, and the ship that holds the
-- player's ship (its context of class ship, without itself) is the claimed one. A ship docked at a station has none.
local function docked_at_ship(ctx,ship)
 if not ctx.is_docked() then
  return false
 end
 local holder=ctx.C.GetContextByClass(ctx.ship,'ship',false)
 return ctx.plain(holder)==ship
end

-- The room given up: the other rules answer for it from now on.
local function aboard_give_up(ctx,why)
 local state=ctx.state
 state.claim_aboard_given_up=state.claim_aboard_given_up or {}
 state.claim_aboard_given_up[state.claim_aboard_room]=true
 return 'claim aboard '..why..' given_up ship='..state.claim_aboard_ship
end

-- A claim objective's room, first reading: the ship and the counts.
local function aboard_begin(ctx)
 local state=ctx.state
 state.claim_aboard_room=ctx.target_id
 state.claim_aboard_ship=claimed_room_ship(ctx)
 state.claim_aboard_docks=0
 state.claim_aboard_getups=0
 state.claim_aboard_reading=nil
 state.claim_aboard_undocks=0
 state.claim_aboard_undock_reading=nil
 state.claim_aboard_walk_readings=0
 state.claim_aboard_walk_progress=nil
end

-- On foot (after the get-up): the objective is done when the player's object becomes the ship, which the walk does or
-- does not do; a walk that leaves the objective's progress where it was for M.BOT_CLAIM_WALK_READINGS readings gives
-- the room up.
local function aboard_walking(ctx)
 local state=ctx.state
 local ship=state.claim_aboard_ship
 local progress=tostring(ctx.progress)..'|'..tostring(ctx.objective_step)
 if state.claim_aboard_walk_progress~=progress then
  state.claim_aboard_walk_progress=progress
  state.claim_aboard_walk_readings=0
 end
 state.claim_aboard_walk_readings=state.claim_aboard_walk_readings+1
 if state.claim_aboard_walk_readings>=M.BOT_CLAIM_WALK_READINGS then
  return aboard_give_up(ctx,'walking no_progress')
 end
 return 'claim aboard walking ship='..ship..' readings='..state.claim_aboard_walk_readings
end

-- Docked at the claimed ship: get up there (the docked menu's "Get Up").
local function aboard_get_up(ctx)
 local state=ctx.state
 local ship=state.claim_aboard_ship
 local since=state.claim_aboard_reading and ctx.readings-state.claim_aboard_reading or nil
 if since and since<M.BOT_TRY_READINGS then
  return 'claim aboard standing ship='..ship
 end
 if state.claim_aboard_getups>=M.BOT_CLAIM_TRIES then
  return aboard_give_up(ctx,'seated')
 end
 ctx.settle()
 state.claim_aboard_getups=state.claim_aboard_getups+1
 state.claim_aboard_reading=ctx.readings
 local stood=ctx.C.GetUp()
 return 'claim aboard getup='..tostring(stood)..' try='..state.claim_aboard_getups..' ship='..ship
end

-- Docked somewhere else (a station, another ship): undock first, since the docking flight ends at once while the ship
-- is docked anywhere. The request again after M.BOT_TRY_READINGS readings still docked, at most M.BOT_CLAIM_TRIES.
local function aboard_undock(ctx)
 local state=ctx.state
 local ship=state.claim_aboard_ship
 local since=state.claim_aboard_undock_reading and ctx.readings-state.claim_aboard_undock_reading or nil
 if since and since<M.BOT_TRY_READINGS then
  return 'claim aboard undocking ship='..ship
 end
 if state.claim_aboard_undocks>=M.BOT_CLAIM_TRIES then
  return aboard_give_up(ctx,'undock_failed')
 end
 ctx.settle()
 state.claim_aboard_undocks=state.claim_aboard_undocks+1
 state.claim_aboard_undock_reading=ctx.readings
 local answer=X4LAN_MISSION_BOT.undock(ctx)
 local text=answer~=nil and ffi.string(answer) or 'nil'
 return 'claim aboard undock='..text..' try='..state.claim_aboard_undocks..' ship='..ship
end

M.rule{name='claim_aboard',order=96,
 when=function(ctx)
  local state=ctx.state
  if not state then
   return false
  end
  local given_up=state.claim_aboard_given_up or {}
  if given_up[ctx.target_id] then
   return false
  end
  if state.claim_aboard_room and state.claim_aboard_room==ctx.target_id then
   return true            -- docked and getting up there (on foot: kind 'none')
  end
  if not M.BOT_CLAIM_OBJECTIVES[ctx.objective_type or ''] then
   return false
  end
  return ctx.kind=='object' and claimed_room_ship(ctx)~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  if state.claim_aboard_room~=ctx.target_id then
   aboard_begin(ctx)
  end
  local ship=state.claim_aboard_ship
  if not ctx.has_ship then
   return aboard_walking(ctx)
  end
  if docked_at_ship(ctx,ship) then
   return aboard_get_up(ctx)
  end
  if ctx.is_docked() then
   return aboard_undock(ctx)
  end
  if state.claim_aboard_docks>=M.BOT_CLAIM_TRIES then
   return aboard_give_up(ctx,'dock_failed')
  end
  state.claim_aboard_docks=state.claim_aboard_docks+1
  ctx.settle()
  return 'claim aboard '..ctx.start_docking(ship)..' try='..state.claim_aboard_docks
 end}
