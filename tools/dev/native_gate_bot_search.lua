-- The area search (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 95, before the guidance
-- flight of rule place at 100, which would only stock and launch deployables for a search objective: none of them finds
-- a lockbox). A search objective is an area to look through for something hidden. The objective.find users it takes:
-- GM_FindObject ("Find: Lockbox", live 23 Nov: the bot flew the guidance, stood still 2 s later and launched every
-- deployable for minutes), the custom "search" step of the Terran cadet start (Ch2_2: the hidden wreck) and the find of
-- RML_LocateObject. The objective.find users it leaves to their own behaviours, by their mission type words
-- (M.BOT_SEARCH_NOT_WORDS): GM_TrackShip / RML_TrackShip (missiontype.intelligence: a moving guidance to follow, the
-- track behaviour), GMC_Supervised_Mining (missiontype.fight), gm_prisonbreak's step 2 (missiontype.destroy), and every
-- deploy or fight mission; also a find that wants a ware (GM_Find_Resources: the resource probes of rule place).
-- A person flies to the guidance sphere and sends long-range scan pulses all round; a pinged object near enough is
-- found (the objective then names it, and the bot's other rules take it), a farther one shrinks the sphere and moves
-- the guidance. So does the bot, with a person's calls only:
--   travel  the guidance autopilot (Shift+A: ToggleAutoPilot), asked again while the ship has not moved from where it was
--           asked (the first ask can come before X4 has the guidance, live 23 Nov). On the way, once two readings give
--           the same heading in the target's sector, the ship faces the centre: the autopilot stops, one pulse goes out
--           ahead (the inbound pulse; the cadet's wreck lies 22 degrees off that bearing seen from the damaged
--           satellite, its playbook's most reliable route) and the guidance is asked again. Arrived where it was asked
--           from, the place is the search's centre
--   sweep   one long-range scan pulse in each of up to six directions (60 degrees of yaw each, the pulse's cone): first
--           ahead, along the heading the ship came in on (no turn needed); then towards a marker of each other
--           direction: any object of the sector the player knows (a station of any owner, a gate, a satellite, a hostile
--           ship), turned to by the autopilot (StartAutoPilot, a click on the object and Shift+A) for a few seconds
--           only, then the autopilot stops and the pulse goes out (below)
--   regroup the guidance autopilot again: a ping that shrank the sphere moved the guidance, and the ship flies to the new
--           centre and sweeps there (pulsing inbound on the way); a guidance that did not move leaves the ship where it
--           is (the next way: a leg)
--   leg     the search pattern: from the centre, the autopilot towards the next leg direction for M.BOT_SEARCH_LEGS
--           metres (longer each round of directions), a sweep at the leg's end, back to the centre by the guidance. A
--           leg flies only at objects it is safe to fly at (not hostile, not a gate, at least M.BOT_SEARCH_LEG_MIN
--           away); a gate or a hostile station gives a leg only when it is M.BOT_SEARCH_LEG_MARGIN beyond the leg's end
--   idle    no leg direction at all: some readings later another sweep where the ship is (a pulse each round)
-- The pulse, as the mission matrix's lrs test (proven for players 1 and 2, 17 Nov; presentation/ui/scan_long.h): the scan
-- mode's key (input action 0x131) through this client's record, the secondary trigger held for a full charge
-- (gate.ui_replay_missile_hold 1, 2.1 s; a full charge is 2 s and is lost 0.2 s later) and released (the send), some
-- seconds in the mode for the pings, the key again to leave it. The charge needs tick-exact timing and a reading comes
-- only every few seconds, so the pulse runs in the bot's per-tick slot (ctx.state.docker, which the docking flight
-- uses: while it runs no rule is asked, and the ship holds still); see the header of M.search_pulse.
-- Feedback: X4 refusing the pulse at the trigger (cannot scan there, the scan mode not on, the trigger not taken)
-- M.BOT_SEARCH_LRS_FAILS times in a row: the search goes on by flight alone (a lockbox is found within 7 km, the cadet's
-- wreck within 2 km) for M.BOT_SEARCH_LRS_RETRY readings or until a new centre, then the pulses are tried again.
-- Not taken: the cases above, a player in a spacesuit (the long-range scan needs a ship: the suit's rule takes it), and a
-- find mission whose objective type X4 does not name (the objective reader's objtype=; the live value of objective.find
-- is not seen yet: if it is not 'find', it belongs in M.BOT_SEARCH_OBJECTIVES).
-- MP: the pulse, the autopilot calls and the keys are this client's player's and replayed in its scope; what X4 makes of
-- a ping is the mission script's: rml_find_object judges the ping and the 7 km proximity by player.entity's distance.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'bool CanPerformLongRangeScan(void);',
  'bool IsKnownToPlayer(UniverseID componentid);'}) do
 pcall(ffi.cdef,line)
end

-- Objective types (GetActiveObjectiveType, without an 'objective.' prefix) that ask for an area search.
M.BOT_SEARCH_OBJECTIVES={find=true}
-- Mission type words that are another kind of job, whatever the objective says: deploying, fighting, tracking a ship
-- (GM_TrackShip is missiontype.intelligence), a course to follow (maintype guidance: rule track's, as the
-- intelligence finds are), supervised mining (missiontype.fight), the prison break (destroy).
M.BOT_SEARCH_NOT_WORDS={drop=true,intelligence=true,coverage=true,destroy=true,fight=true,kill=true,
 track=true,trackship=true,mining=true,prisonbreak=true,guidance=true}
-- Custom objectives that are a search, by the text id of their action (compared with ReadText at run time):
-- gs_terran1.xml Ch2_2_Rescue, objective.custom customaction {30284,1015} on a place with a radius of 13 km.
M.BOT_SEARCH_ACTION_TEXTS={{30284,1015}}

M.BOT_SEARCH_MODE_ACTION=0x131    -- input action TOGGLE_LONGRANGE_SCAN_MODE (305; menu_docked's scan_longrange entry)
M.BOT_SEARCH_MODE_ACTIVITY='scan_longrange'   -- GetPlayerActivity() while the mode is on
M.BOT_SEARCH_MODE_SETTLE=60       -- ticks from the mode's key to the trigger (the mission matrix's lrs test: 2 s)
M.BOT_SEARCH_CHARGE=63            -- ticks the trigger is held: 2.1 s at 30 ticks a second (full at 2 s, lost at 2.2 s)
M.BOT_SEARCH_LISTEN=150           -- ticks in the mode after the send, for the pings (5 s), before the key again
M.BOT_SEARCH_LRS_FAILS=2          -- refusals in a row at the trigger before the search goes on by flight alone
M.BOT_SEARCH_LRS_RETRY=30         -- readings by flight alone before the pulses are tried again
M.BOT_SEARCH_DIRECTIONS=6         -- yaw directions of a sweep (the pulse's cone is 60 degrees wide)
M.BOT_SEARCH_MARKER_MIN=500       -- metres: a marker nearer than this has no bearing worth turning to
M.BOT_SEARCH_LEG_MIN=3000         -- metres: an object nearer than this gives no leg direction
M.BOT_SEARCH_LEG_MARGIN=20000     -- metres a gate or hostile station must lie beyond a leg's end to give its direction
M.BOT_SEARCH_AIM_MOVED=100        -- metres flown between two readings before the heading can be judged
M.BOT_SEARCH_AIM_TOLERANCE=20     -- degrees between two headings, or a heading and a bearing: the same direction
M.BOT_SEARCH_AIM_READINGS=3       -- readings of turning before the pulse goes out anyway
M.BOT_SEARCH_MOVED=500            -- metres: the guidance autopilot moved the ship (it did not just end where it began)
M.BOT_SEARCH_SAME_CENTRE=2000     -- metres: back at the centre the search began from (the guidance has not moved)
M.BOT_SEARCH_GUIDANCE_TRIES=2     -- asks of the guidance autopilot before the ship is taken to be where it leads
M.BOT_SEARCH_LEGS={15000,30000,45000}   -- metres of a leg in the first, second and later rounds of directions
M.BOT_SEARCH_LEG_READINGS=60      -- readings a leg may take at most
M.BOT_SEARCH_IDLE=6               -- readings to wait when there is no leg direction, before a sweep again
-- Classes a leg may fly at (they keep still or move slowly, and the autopilot stops safely before them).
M.BOT_SEARCH_LEG_CLASSES={'station','ship','satellite','navbeacon','resourceprobe'}
-- Classes that are never a direction: hidden things a person does not see until found, and the player's suit.
M.BOT_SEARCH_NEVER_CLASSES={'lockbox','spacesuit'}
M.BOT_SEARCH_GATE_CLASSES={'gate','highwayentrygate'}

-- The owners whose objects give the directions: every faction the hunt knows, the player's own (satellites and
-- beacons), and nobody's (abandoned ships, ownerless objects). A copy, so the hunt's own list is left as it is.
M.BOT_SEARCH_FACTIONS={}
for _,faction in ipairs(M.BOT_HUNT_FACTIONS or {'argon','antigone','paranid','holyorder','teladi','ministry','split',
 'freesplit','terran','pioneers','boron','xenon','khaak','scaleplate','buccaneers'}) do
 M.BOT_SEARCH_FACTIONS[#M.BOT_SEARCH_FACTIONS+1]=faction
end
M.BOT_SEARCH_FACTIONS[#M.BOT_SEARCH_FACTIONS+1]='player'
M.BOT_SEARCH_FACTIONS[#M.BOT_SEARCH_FACTIONS+1]='ownerless'

local FULL_TURN=360

-- An object's place in its sector (metres): {x, y, z}, or nil when it cannot be read.
function M.search_position(ctx,id)
 local ok,place=pcall(ctx.C.GetObjectPositionInSector,id)
 if not ok or place==nil then
  return nil
 end
 return {x=tonumber(place.x) or 0,y=tonumber(place.y) or 0,z=tonumber(place.z) or 0}
end

function M.search_distance(from,to)
 local dx=to.x-from.x
 local dy=to.y-from.y
 local dz=to.z-from.z
 return math.sqrt(dx*dx+dy*dy+dz*dz)
end

-- The yaw from one place to another in the sector's frame: degrees 0..360, 0 along +z, 90 along +x. Both the heading
-- (from two places of the ship) and an object's bearing are measured this way, so their difference does not depend on
-- the sign X4 gives its own yaw.
function M.search_bearing(from,to)
 local degrees=math.deg(math.atan2(to.x-from.x,to.z-from.z))
 return degrees%FULL_TURN
end

function M.search_angle_gap(first,second)
 local gap=math.abs(first-second)%FULL_TURN
 return math.min(gap,FULL_TURN-gap)
end

-- Whether a text id's text is this text (ReadText at run time, so the game's language does not matter).
local function is_text(ctx,text,page,id)
 if text==nil or text=='' or not ctx.env.ReadText then
  return false
 end
 local ok,wanted=pcall(ctx.env.ReadText,page,id)
 return ok and wanted~=nil and tostring(wanted)==text
end

local function is_any_class(C,id,classes)
 for _,class in ipairs(classes) do
  if C.IsComponentClass(id,class) then
   return true
  end
 end
 return false
end

-- Whether the objective asks for an area search (see the header): read only.
function M.search_wanted(ctx)
 if not (ctx.has_ship and ctx.kind=='place') or ctx.C==nil then
  return false
 end
 if ctx.C.IsComponentClass(ctx.ship,'spacesuit') then
  return false        -- the long-range scan needs a ship; the suit is the suit rule's
 end
 if M.any(ctx.words,M.BOT_SEARCH_NOT_WORDS) then
  return false
 end
 for _,ware in ipairs(ctx.wares or {}) do
  if not ware.inventory then
   return false        -- a find that wants a resource (GM_Find_Resources): the resource probes' job
  end
 end
 if type(M.deploy_mode)=='function' and M.deploy_mode(ctx)=='resource' then
  return false         -- the deploy rule's resource find (native_gate_bot_deploy.lua: its probes), by its own reading
 end
 local objective=tostring(ctx.objective_type or ''):lower():gsub('^objective%.','')
 if M.BOT_SEARCH_OBJECTIVES[objective] then
  return true
 end
 for _,text_id in ipairs(M.BOT_SEARCH_ACTION_TEXTS) do
  if is_text(ctx,ctx.objective_action_text,text_id[1],text_id[2]) or is_text(ctx,ctx.text,text_id[1],text_id[2]) then
   return true
  end
 end
 -- No objective type named (''): the mission's type word 'find' alone does not tell a lockbox search from a resource
 -- find, so such a mission stays with the place rule's deployables (probes first).
 return false
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Directions: the objects of the player's sector, the markers a sweep turns to, the directions a leg flies.

-- Whether the player knows the object (it is on the player's map); true when it cannot be read.
local function known(ctx,id)
 local ok,answer=pcall(ctx.C.IsKnownToPlayer,id)
 return not ok or answer~=false
end

-- One object as a direction: {lua, id, digits, place, hostile, gate, station, leg_class}, or nil when it can give none.
function M.search_object(ctx,object,digits)
 local C=ctx.C
 local id=ctx.u64(digits)
 if is_any_class(C,id,M.BOT_SEARCH_NEVER_CLASSES) or not known(ctx,id) then
  return nil
 end
 local place=M.search_position(ctx,id)
 if not place then
  return nil
 end
 local read,enemy=pcall(ctx.env.GetComponentData,object,'isenemy')
 return {lua=object,id=id,digits=digits,place=place,
  hostile=read and enemy==true,
  gate=is_any_class(C,id,M.BOT_SEARCH_GATE_CLASSES),
  station=C.IsComponentClass(id,'station'),
  leg_class=is_any_class(C,id,M.BOT_SEARCH_LEG_CLASSES)}
end

-- Every object of the player's sector that can give a direction, each once: the objects of M.BOT_SEARCH_FACTIONS
-- (GetContainedObjectsByOwner) and the sector's stations of any owner (GetContainedStations). Read only.
function M.search_objects(ctx)
 local env=ctx.env
 local ok,sector=pcall(env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return {}
 end
 local own=ctx.plain(ctx.ship)
 local seen={}
 local objects={}
 local function add_all(list)
  for _,object in ipairs(type(list)=='table' and list or {}) do
   local digits=ctx.plain(env.ConvertIDTo64Bit(object))
   if not seen[digits] and digits~=own then
    seen[digits]=true
    objects[#objects+1]=M.search_object(ctx,object,digits)
   end
  end
 end
 for _,faction in ipairs(M.BOT_SEARCH_FACTIONS) do
  local found,list=pcall(env.GetContainedObjectsByOwner,faction,sector)
  if found then
   add_all(list)
  end
 end
 if type(env.GetContainedStations)=='function' then
  local found,list=pcall(env.GetContainedStations,sector,true)
  if found then
   add_all(list)
  end
 end
 return objects
end

-- Per yaw slot around `reference` (degrees; slot 0 is centred on it), the accepted object whose bearing from here is
-- nearest the slot's middle: slot -> object.
local function best_per_slot(here,objects,reference,accept)
 local width=FULL_TURN/M.BOT_SEARCH_DIRECTIONS
 local best={}
 local best_gap={}
 for _,object in ipairs(objects) do
  if accept(object,M.search_distance(here,object.place)) then
   local relative=(M.search_bearing(here,object.place)-reference)%FULL_TURN
   local slot=math.floor((relative+width/2)/width)%M.BOT_SEARCH_DIRECTIONS
   local off_middle=M.search_angle_gap(relative,slot*width)
   if not best[slot] or off_middle<best_gap[slot] then
    best[slot]=object
    best_gap[slot]=off_middle
   end
  end
 end
 return best
end

-- The sweep's directions from here: {ahead=true} first when the heading is known (the ship already faces it), then a
-- marker for each other slot of yaw (any object, M.BOT_SEARCH_MARKER_MIN away or more: only the turn flies at it).
-- With nothing at all, one pulse ahead.
function M.search_markers(here,objects,heading)
 local best=best_per_slot(here,objects,heading or 0,function(object,distance)
  return distance>=M.BOT_SEARCH_MARKER_MIN
 end)
 local directions={}
 local first_slot=0
 if heading then
  directions[1]={ahead=true}
  first_slot=1
 end
 for slot=first_slot,M.BOT_SEARCH_DIRECTIONS-1 do
  if best[slot] then
   directions[#directions+1]=best[slot]
  end
 end
 if #directions==0 then
  directions[1]={ahead=true}
 end
 return directions
end

local function safe_for_leg(object,distance)
 return object.leg_class and not object.hostile and not object.gate and distance>=M.BOT_SEARCH_LEG_MIN
end

local function far_only_for_leg(object,distance)
 local hostile_station=object.station and object.hostile
 return (object.gate or hostile_station) and distance>=M.BOT_SEARCH_LEG_MIN
end

-- The legs' directions from the centre, by slot of yaw: an object safe to fly at where there is one, else a gate or a
-- hostile station marked far_only (a leg takes it only when it lies M.BOT_SEARCH_LEG_MARGIN beyond the leg's end).
function M.search_leg_directions(here,objects)
 local safe=best_per_slot(here,objects,0,safe_for_leg)
 local far=best_per_slot(here,objects,0,far_only_for_leg)
 local directions={}
 for slot=0,M.BOT_SEARCH_DIRECTIONS-1 do
  local object=safe[slot] or far[slot]
  if object then
   directions[#directions+1]={lua=object.lua,digits=object.digits,place=object.place,far_only=safe[slot]==nil}
  end
 end
 return directions
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The pulse.

-- Whether the scan mode is on: true or false from GetPlayerActivity, nil when it cannot be read.
function M.search_mode_on(env)
 if type(env.GetPlayerActivity)~='function' then
  return nil
 end
 local ok,activity=pcall(env.GetPlayerActivity)
 if not ok then
  return nil
 end
 return activity==M.BOT_SEARCH_MODE_ACTIVITY
end

-- Whether X4 lets this client's player scan now (the dock menu's test for its long-range scan entry): nil if unknown.
local function can_scan(ctx)
 local ok,answer=pcall(ctx.C.CanPerformLongRangeScan)
 if not ok then
  return nil
 end
 return answer==true
end

-- A refusal at the trigger; M.BOT_SEARCH_LRS_FAILS of them in a row and the search flies without pulses for a while.
local function refused(ctx,search,why)
 search.result=why
 search.lrs_fails=search.lrs_fails+1
 if search.lrs_fails>=M.BOT_SEARCH_LRS_FAILS then
  search.lrs_off=true
  search.lrs_off_at=ctx.readings
 end
end

-- The pulses are tried again M.BOT_SEARCH_LRS_RETRY readings after they were given up, or at a new centre.
local function lrs_again(search)
 search.lrs_off=false
 search.lrs_off_at=nil
 search.lrs_fails=0
end

-- One long-range scan pulse, tick by tick: the mode's key at tick 1, the trigger held at M.BOT_SEARCH_MODE_SETTLE,
-- released M.BOT_SEARCH_CHARGE ticks later (the send), the key again M.BOT_SEARCH_LISTEN ticks after that. It runs in
-- the bot's per-tick slot (ctx.state.docker: the module steps it every tick, asks no rule while it is there and drops
-- it when it is done), the only per-tick hook a rule file has today. The trigger is held only while the mode is known to
-- be on (presentation/ui/scan_long.h stops missiles only then); the key is pressed back only while the mode is known to be on.
-- The outcome is in search.result for the next reading: 'sent', or the refusal: 'cannot_scan' (CanPerformLongRangeScan
-- at the trigger), 'mode_unknown' (GetPlayerActivity cannot be read: no key is pressed at all), 'mode_refused' (X4 did
-- not switch the mode on) or 'hold_refused' (the gate took no trigger).
function M.search_pulse(ctx,search)
 local gate=ctx.tools.gate
 local env=ctx.env
 local settle=M.BOT_SEARCH_MODE_SETTLE
 local release=settle+M.BOT_SEARCH_CHARGE
 local leave=release+M.BOT_SEARCH_LISTEN
 local pulse={done=false}
 local holding=false
 local function mode_key()
  gate.pilot_stock_inject('action',M.BOT_SEARCH_MODE_ACTION,0)
 end
 local function give_up(why,key_back)
  refused(ctx,search,why)
  if key_back then
   mode_key()
  end
  pulse.done=true
 end
 local function at_start()
  local mode=M.search_mode_on(env)
  if mode==nil then
   give_up('mode_unknown',false)
  elseif mode==false then
   mode_key()
  end
 end
 local function at_settle()
  local mode=M.search_mode_on(env)
  if can_scan(ctx)==false then
   give_up('cannot_scan',mode==true)
  elseif mode==nil then
   give_up('mode_unknown',false)
  elseif mode==false then
   give_up('mode_refused',false)
  elseif type(gate.ui_replay_missile_hold)~='function' or gate.ui_replay_missile_hold(1)~=1 then
   give_up('hold_refused',true)
  else
   holding=true
  end
 end
 local function at_release()
  holding=false
  gate.ui_replay_missile_hold(0)
  search.pulses=search.pulses+1
  search.result='sent'
  search.lrs_fails=0
 end
 local function at_leave()
  if M.search_mode_on(env)==true then
   mode_key()
  end
  pulse.done=true
 end
 -- the bot's end in the middle of a charge (the module's stop() calls a per-tick work's release): the trigger let go
 function pulse.release()
  if holding then
   holding=false
   gate.ui_replay_missile_hold(0)
  end
 end
 function pulse.step(i)
  if i==1 then
   at_start()
  elseif i==settle then
   at_settle()
  elseif i==release then
   at_release()
  elseif i>=leave then
   at_leave()
  end
  return nil
 end
 search.result='charging'
 ctx.state.dock_i=0
 ctx.state.docker=pulse
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The search's ways, one call a reading; each returns the action text.

local start_sweep
local start_leg

local function stop_autopilot(ctx)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
end

-- The pulse in the direction the ship faces now (the autopilot stopped first: travel mode would end the scan mode);
-- the search goes on with phase `after`.
local function pulse_here(ctx,search,label,after)
 stop_autopilot(ctx)
 search.phase=after
 if search.lrs_off then
  return 'search lrs_off '..label
 end
 M.search_pulse(ctx,search)
 return 'search lrs pulse '..label..' pulses='..search.pulses
end

-- The guidance autopilot, asked from here.
local function ask_guidance(ctx,search,here)
 search.phase='travel'
 search.travel_from=here
 search.travel_tries=search.travel_tries+1
 ctx.C.ToggleAutoPilot(false)
 return 'search guidance try='..search.travel_tries
end

-- Whether the objective's place is in the player's sector (true when the objective names none or it cannot be read):
-- the inbound pulse is for the search area's sector, not for the sectors on the way.
local function in_target_sector(ctx,search)
 if tonumber(ctx.target)==0 or search.sector_lua==nil then
  return true
 end
 if ctx.class=='sector' then
  return ctx.plain(ctx.target)==ctx.plain(ctx.env.ConvertIDTo64Bit(search.sector_lua))
 end
 local ok,place_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.target),'sectorid')
 if not ok or place_sector==nil then
  return true
 end
 return tostring(place_sector)==search.sector
end

local function inbound_wanted(ctx,search)
 return not search.flight_pulsed and search.heading_steady and not search.lrs_off and in_target_sector(ctx,search)
end

-- Arrived where the guidance led: back at the centre after a leg (the next leg), or a centre to sweep.
local function arrive(ctx,search,here)
 search.flight_from=nil
 local same=search.centre~=nil and M.search_distance(here,search.centre)<M.BOT_SEARCH_SAME_CENTRE
 if same and search.legs>0 then
  return start_leg(ctx,search,here,'back')
 end
 if not same then
  lrs_again(search)          -- a new centre: X4 gets another chance at the pulses
 end
 search.centre=here
 search.legs=0
 return start_sweep(ctx,search,here,'arrived',true)
end

local function travel(ctx,search,here)
 local C=ctx.C
 if search.flight_from==nil then
  if C.IsAutoPilotActive() then
   ctx.env.StopAutoPilot()    -- our autopilot to an object; Shift+A would end it, not fly to the guidance
   return 'search stop'
  end
  search.flight_from=here
  search.flight_pulsed=false
  search.travel_tries=0
  return ask_guidance(ctx,search,here)
 end
 local flown=M.search_distance(search.flight_from,here)
 if C.IsAutoPilotActive() then
  if inbound_wanted(ctx,search) then
   search.flight_pulsed=true
   return pulse_here(ctx,search,'inbound','resume')
  end
  return 'search travel moved='..math.floor(flown)
 end
 if M.search_distance(search.travel_from,here)>=M.BOT_SEARCH_MOVED then
  return arrive(ctx,search,here)
 end
 if search.travel_tries<M.BOT_SEARCH_GUIDANCE_TRIES then
  return ask_guidance(ctx,search,here)
 end
 if flown>=M.BOT_SEARCH_MOVED then
  return arrive(ctx,search,here)    -- it flew before an inbound pulse, and the guidance has nowhere further to go
 end
 search.flight_from=nil
 if not search.centre then
  search.centre=here
  search.legs=0
  return start_sweep(ctx,search,here,'here',true)
 end
 return start_leg(ctx,search,here,'guidance_still')
end

-- After the inbound pulse: the guidance autopilot again, the same flight.
local function resume(ctx,search,here)
 search.travel_tries=0
 return 'search resume '..ask_guidance(ctx,search,here)
end

-- The next direction of the sweep: the pulse ahead, the autopilot towards a marker, or the sweep's end (the guidance
-- again).
local function next_direction(ctx,search,before)
 search.direction=search.direction+1
 local count=#search.directions
 local prefix=before and before..' ' or ''
 if search.lrs_off then
  search.phase='travel'
  search.flight_from=nil
  return prefix..'search sweep skipped lrs_off'
 end
 if search.direction>count then
  search.phase='travel'
  search.flight_from=nil
  return prefix..'search sweep done pulses='..search.pulses
 end
 local direction=search.directions[search.direction]
 local label='dir='..search.direction..'/'..count
 if direction.ahead then
  return prefix..pulse_here(ctx,search,label..' ahead','swept')
 end
 ctx.env.StartAutoPilot(direction.lua)
 search.phase='aim'
 search.aim_readings=0
 search.heading=nil           -- the ship turns: the heading is measured anew
 return prefix..'search aim '..label..' id='..direction.digits
end

function start_sweep(ctx,search,here,why,at_centre)
 local objects=M.search_objects(ctx)
 search.directions=M.search_markers(here,objects,search.heading)
 if at_centre then
  search.leg_directions=M.search_leg_directions(here,objects)
 end
 search.direction=0
 return next_direction(ctx,search,'search sweep '..why..' directions='..#search.directions)
end

-- Turning towards the marker: facing it (the heading measured this reading within M.BOT_SEARCH_AIM_TOLERANCE of its
-- bearing), or M.BOT_SEARCH_AIM_READINGS readings of turning, and the pulse goes out.
local function aim(ctx,search,here)
 local direction=search.directions[search.direction]
 local label='dir='..search.direction..'/'..#search.directions
 search.aim_readings=search.aim_readings+1
 local facing=search.heading_now and
  M.search_angle_gap(search.heading,M.search_bearing(here,direction.place))<=M.BOT_SEARCH_AIM_TOLERANCE
 if facing then
  return pulse_here(ctx,search,label..' aligned','swept')
 end
 if search.aim_readings>=M.BOT_SEARCH_AIM_READINGS then
  return pulse_here(ctx,search,label..' aim_timeout','swept')
 end
 return 'search aim turning '..label
end

-- The leg direction from `first` on in the rotation that may be flown `length` metres from here.
local function pick_leg(directions,first,here,length)
 local count=#directions
 for offset=0,count-1 do
  local direction=directions[(first+offset-1)%count+1]
  local room=M.search_distance(here,direction.place)
  if not direction.far_only or room>=length+M.BOT_SEARCH_LEG_MARGIN then
   return direction
  end
 end
 return nil
end

-- A leg of the search pattern from where the ship is, towards the next of the centre's leg directions.
function start_leg(ctx,search,here,why)
 local directions=search.leg_directions or {}
 local count=#directions
 local next_leg=search.legs+1
 local round=count>0 and math.ceil(next_leg/count) or 1
 local length=M.BOT_SEARCH_LEGS[math.min(round,#M.BOT_SEARCH_LEGS)]
 local direction=count>0 and pick_leg(directions,next_leg,here,length) or nil
 if not direction then
  search.phase='idle'
  search.idle=0
  return 'search no_leg_direction '..why
 end
 search.legs=next_leg
 ctx.env.StartAutoPilot(direction.lua)
 search.phase='leg'
 search.leg_from=here
 search.leg_length=length
 search.leg_readings=0
 return 'search leg='..search.legs..' '..why..' id='..direction.digits..' length='..length
end

local function leg(ctx,search,here)
 search.leg_readings=search.leg_readings+1
 local travelled=math.floor(M.search_distance(search.leg_from,here))
 local ended=not ctx.C.IsAutoPilotActive() and search.leg_readings>1
 if travelled>=search.leg_length or ended or search.leg_readings>=M.BOT_SEARCH_LEG_READINGS then
  return start_sweep(ctx,search,here,'leg_end travelled='..travelled,false)
 end
 return 'search leg='..search.legs..' travelled='..travelled
end

-- No leg direction: wait some readings, then another sweep where the ship is (a pulse each round), and the guidance.
local function idle(ctx,search,here)
 search.idle=search.idle+1
 if search.idle<M.BOT_SEARCH_IDLE then
  return 'search idle '..search.idle
 end
 return start_sweep(ctx,search,here,'idle',true)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Each reading: the state, the sector, the heading.

-- The search's state for this mission's objective (ctx.state.search), new when the objective's step changed.
local function search_state(ctx)
 local key=ctx.mission.id..'|'..ctx.progress..'|'..ctx.text
 local search=ctx.state.search
 if not search or search.key~=key then
  search={key=key,phase='travel',pulses=0,lrs_fails=0,lrs_off=false,legs=0,travel_tries=0,result='-'}
  ctx.state.search=search
 end
 return search
end

-- The ship changed sector (a gate on the way): places of two sectors are not comparable, so the search forgets the
-- ones it kept. A guidance flight goes on from here; any other way ends, and the guidance is asked again.
local function sector_changed(search,here)
 search.last_place=nil
 search.heading=nil
 search.heading_steady=false
 search.centre=nil
 search.leg_directions=nil
 search.legs=0
 if search.phase=='travel' and search.flight_from then
  search.flight_from=here
  search.travel_from=here
  search.travel_tries=0
  return 'search sector_changed'
 end
 search.phase='travel'
 search.flight_from=nil
 return 'search sector_changed'
end

-- The sector the ship is in now (its text, for comparing, and its Lua ID); a change is said in the returned words.
local function check_sector(ctx,search,here)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or sector==nil then
  return nil
 end
 local previous=search.sector
 search.sector=tostring(sector)
 search.sector_lua=sector
 if previous~=nil and previous~=search.sector then
  return sector_changed(search,here)
 end
 return nil
end

-- The heading from the last reading's place (degrees), when the ship flew M.BOT_SEARCH_AIM_MOVED or more since; it is
-- steady when it lies within M.BOT_SEARCH_AIM_TOLERANCE of the heading before. A ship standing still keeps its heading.
local function track_heading(search,here)
 local previous=search.last_place
 search.last_place=here
 search.heading_now=false
 search.heading_steady=false
 if not previous or M.search_distance(previous,here)<M.BOT_SEARCH_AIM_MOVED then
  return
 end
 local heading=M.search_bearing(previous,here)
 search.heading_steady=search.heading~=nil and
  M.search_angle_gap(heading,search.heading)<=M.BOT_SEARCH_AIM_TOLERANCE
 search.heading=heading
 search.heading_now=true
end

local function step_phase(ctx,search,here,last)
 local phase=search.phase
 if phase=='aim' then
  return aim(ctx,search,here)
 elseif phase=='swept' then
  return next_direction(ctx,search,nil)..' last='..last
 elseif phase=='resume' then
  return resume(ctx,search,here)..' last='..last
 elseif phase=='leg' then
  return leg(ctx,search,here)
 elseif phase=='idle' then
  return idle(ctx,search,here)
 end
 return travel(ctx,search,here)
end

M.rule{name='search',order=95,
 when=function(ctx)
  return M.search_wanted(ctx)
 end,
 act=function(ctx)
  ctx.guns(false)
  if ctx.is_docked() then
   local answer=X4LAN_MISSION_BOT.undock(ctx)
   return 'search undock '..(answer~=nil and ffi.string(answer) or 'nil')
  end
  local search=search_state(ctx)
  local here=M.search_position(ctx,ctx.ship)
  if not here then
   return 'search no_position '..ctx.fly_guidance(ctx.text,false)
  end
  if search.lrs_off and ctx.readings-search.lrs_off_at>=M.BOT_SEARCH_LRS_RETRY then
   lrs_again(search)
  end
  local changed=check_sector(ctx,search,here)
  track_heading(search,here)
  local action=step_phase(ctx,search,here,search.result)
  if changed then
   return changed..' '..action
  end
  return action
 end}
