-- Plan op 'go' (a helper of the mission sweep's plans, registered with X4LAN_MISSION_BOT.op of
-- tools/dev/native_gate_mission_bot.lua): this client's player goes somewhere without a mission, as a person does it:
-- the map's Plot course (SetGuidance, with an offset for a place in a sector) and the autopilot (Shift+A to the course,
-- ToggleAutoPilot; for an object the map's "Autopilot", StartAutoPilot). For the plots whose next step needs the player
-- somewhere first: within 30 km of the Erlking, 75 km of a gate, in a guild's sector ...
-- (The name 'travel' is the replay core's own op: travel mode on. This op is 'go'.)
--
--   {tick,'go',TARGET[,OFFSET[,NEAR[,FLAGS]]]}
--   TARGET  'sector:<macro>'                 a sector by its macro (e.g. cluster_502_sector001_macro), from the galaxy's
--                                            lists (the known sectors first, as the map lists them)
--           'object:<macro>@<sector macro>'  the nearest object of that macro in that sector: a station, or an object of
--                                            one of TRAVEL_OWNERS (a ship, a gate)
--           'slot:<k>'                       slot k's ship
--           'saved:<name>'                   a saved ID of the plan
--           'id:<digits>'                    a component by its runtime ID
--           'end'                            Remove course: the course ends and the autopilot stops
--   OFFSET  {x,y,z} in metres from the target (a sector: in the sector's frame); 0 or none: the target itself
--   NEAR    metres: arrived within this distance (0 or none: TRAVEL_NEAR_PLACE at a place, TRAVEL_NEAR_OBJECT at an
--           object); a sector without an offset: arrived once the ship is in the sector
--   FLAGS   words: 'travel' = travel mode (the J key's activity) on a leg longer than TRAVEL_MODE_FROM or into another
--           sector; 'keep' = at the arrival leave the autopilot and the course as they are
--
-- One call does one thing and answers it: 'plotted ...' (the course is set), 'autopilot ...' (the autopilot asked),
-- 'flying ...', 'stopped ...' (waiting for the asked autopilot), 'again ...' (it stopped short: asked again),
-- 'arrived ...'; every answer ends with distance=<metres or -> guidance=<the course's component or none> asked=<n>.
-- A call goes on from the last call for the same TARGET and OFFSET (one leg per client), so a chain step polls it to
-- the arrival (60 ticks apart: longer than the replay's delay between a captured call and its apply):
--   {'erlking','poll','^arrived',60,36000,'go','object:ship_pir_xl_battleship_01_a_macro@cluster_502_sector001_macro',0,30000}
--
-- LOCKSTEP: NOT CANONICAL. It is this client's player's own call, run where the map's click runs (scoped: the
-- presentation scope, where X4's player is this client's player and GetPlayerOccupiedShipID this player's ship); it
-- decides from this client's own course and lists, which only a person's call may do. Its calls:
--   SetGuidance, EndGuidance   a course is its client's own and is not captured: what X4's Guidance script makes for it
--                              takes local runtime IDs (determinism/creation/guidance_local.h, native_gate_guidance_local, a session
--                              default). For players 2..N the course becomes player k's active mission on client k
--                              (players/missions/mission_owners.h 'active', 21 Nov) and native_gate_player_guidance.xml measures
--                              its arrival from player k's ship, so Shift+A has the course as its target there too.
--   ToggleAutoPilot, StartAutoPilot, StopAutoPilot
--                              the autopilot family (presentation/ui/replay/ui_replay.h, 0x72bf20 start / 0x72bb10 stop): captured,
--                              the target resolved on this client from its own course and carried with the event,
--                              applied in this player's scope on every client.
--   StartPlayerActivity('travel')  the travel family (0x9fd120): captured as the J key is.
--   reads                      GetClusters, GetSectors, GetContainedStations, GetContainedObjectsByOwner,
--                              GetComponentData, GetDistanceBetween, GetObjectPositionInSector, IsComponentClass,
--                              IsAutoPilotActive, GetActiveGuidanceMissionComponent, GetPlayerActivity,
--                              CanStartTravelMode.
-- Not the map's GetZoneAt: the map plots a place in a sector on the zone at that place (GetZoneAt(sector, offset)),
-- which may make a temporary zone where there is none; no family captures it, and a zone made in a local phase would
-- take a shared runtime ID on one client only (not verified either way, so not called). The course is set on the sector
-- itself with the offset in the sector's frame: md/guidance.xml takes any space (AtSpace: the ship has the sector as
-- its context; NearComponent: distanceto.[$Target, $Offset]).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'void SetGuidance(UniverseID componentid, UIPosRot offset);',
  'void EndGuidance(void);',
  'bool ToggleAutoPilot(bool checkonly);',
  'bool IsAutoPilotActive(void);',
  'UniverseID GetPlayerOccupiedShipID(void);',
  'float GetDistanceBetween(UniverseID component1id, UniverseID component2id);',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'bool IsComponentClass(UniverseID componentid, const char* classname);',
  'bool CanStartTravelMode(UniverseID objectid);',
  'void StartPlayerActivity(const char* activityid);'}) do
 pcall(ffi.cdef,line)
end

M.TRAVEL_NEAR_PLACE=3000     -- metres from a place in a sector: arrived (the autopilot to a course ends at it)
M.TRAVEL_NEAR_OBJECT=6000    -- metres from an object: arrived (X4's autopilot stops at a station's safe distance)
M.TRAVEL_MODE_FROM=20000     -- metres: a leg longer than this asks for travel mode (flag 'travel')
M.TRAVEL_ASK_AGAIN=2         -- calls without a flying autopilot before it is asked again
-- the owners whose objects 'object:' looks through besides the stations (ships of the plots, gates: ownerless)
M.TRAVEL_OWNERS={'ownerless','loanshark','scaleplate','buccaneers','yaki','fallensplit','smuggler','scavenger',
 'xenon','khaak','alliance','antigone','argon','boron','court','freesplit','hatikvah','holyorder','holyorderfanatic',
 'kaori','ministry','paranid','pioneers','split','teladi','terran','trinity','player'}

-- This client's leg: the one TARGET and OFFSET the calls go on with (a new one replaces it).
M.travel_leg=nil

-- an ID's decimal digits: from a 64-bit cdata's text ('123ULL') or a plain number
local function plain(id)
 return tostring(id):match('(%d+)') or '0'
end

local function u64(env,digits)
 return ffi.new('UniverseID',env.ConvertStringTo64Bit(digits))
end

-- a Lua component's digits (GetClusters and their kind answer Lua IDs)
local function lua_digits(env,component)
 local ok,converted=pcall(env.ConvertIDTo64Bit,component)
 if not ok or converted==nil then
  return '0'
 end
 return plain(converted)
end

local function read(env,component,field)
 local ok,value=pcall(env.GetComponentData,component,field)
 if ok then
  return value
 end
 return nil
end

local function lower(text)
 return string.lower(tostring(text or ''))
end

-- The sector of that macro as a Lua ID: the known sectors first (as the map lists them), then every sector.
local function find_sector(env,macro)
 local wanted=lower(macro)
 for _,known_only in ipairs({true,false}) do
  local ok,clusters=pcall(env.GetClusters,known_only)
  for _,cluster in ipairs(ok and type(clusters)=='table' and clusters or {}) do
   local found,sectors=pcall(env.GetSectors,cluster)
   for _,sector in ipairs(found and type(sectors)=='table' and sectors or {}) do
    if lower(read(env,sector,'macro'))==wanted then
     return sector
    end
   end
  end
 end
 return nil
end

-- Every station of the sector and every object of TRAVEL_OWNERS in it.
local function sector_objects(env,sector)
 local objects={}
 local ok,stations=pcall(env.GetContainedStations,sector,true)
 for _,station in ipairs(ok and type(stations)=='table' and stations or {}) do
  objects[#objects+1]=station
 end
 for _,owner in ipairs(M.TRAVEL_OWNERS) do
  local found,owned=pcall(env.GetContainedObjectsByOwner,owner,sector)
  for _,object in ipairs(found and type(owned)=='table' and owned or {}) do
   objects[#objects+1]=object
  end
 end
 return objects
end

-- The nearest object of that macro in the sector of that macro, as {id, lua, digits}, or nil and why.
local function find_object(tools,macro,sector_macro,ship)
 local env=tools.env
 local sector=find_sector(env,sector_macro)
 if not sector then
  return nil,'no sector '..tostring(sector_macro)
 end
 local wanted=lower(macro)
 local best
 local best_distance
 for _,object in ipairs(sector_objects(env,sector)) do
  if lower(read(env,object,'macro'))==wanted then
   local digits=lua_digits(env,object)
   local id=u64(env,digits)
   local ok,distance=pcall(tools.C.GetDistanceBetween,ship,id)
   distance=ok and tonumber(distance) or -1
   -- one in another sector than the ship (-1) is taken only when none is measured
   local nearer=best==nil or (distance>=0 and (best_distance<0 or distance<best_distance))
   if nearer then
    best={id=id,lua=object,digits=digits}
    best_distance=distance
   end
  end
 end
 if not best then
  return nil,'no object '..tostring(macro)..' in '..tostring(sector_macro)
 end
 return best
end

-- TARGET as {id=<UniverseID>, lua=<Lua ID>, digits, sector=<true for a sector>}, or nil and why.
local function resolve(tools,target,ship)
 local env=tools.env
 local kind,rest=tostring(target):match('^(%a+):(.+)$')
 if kind=='sector' then
  local sector=find_sector(env,rest)
  if not sector then
   return nil,'no sector '..rest
  end
  local digits=lua_digits(env,sector)
  return {id=u64(env,digits),lua=sector,digits=digits,sector=true}
 end
 if kind=='object' then
  local macro,sector_macro=rest:match('^([^@]+)@(.+)$')
  if not macro then
   return nil,'object needs <macro>@<sector macro>'
  end
  return find_object(tools,macro,sector_macro,ship)
 end
 local resolved
 if kind=='slot' then
  local slot=tonumber(rest)
  resolved={id=tools.slot_id(slot),lua=tools.slot_lua(slot)}
 elseif kind=='saved' then
  resolved={id=tools.saved_id(rest),lua=tools.saved_lua(rest)}
 elseif kind=='id' then
  resolved={id=u64(env,plain(rest)),lua=env.ConvertStringToLuaID(plain(rest))}
 else
  return nil,'unknown target '..tostring(target)
 end
 resolved.digits=plain(resolved.id)
 local ok,is_sector=pcall(tools.C.IsComponentClass,resolved.id,'sector')
 resolved.sector=ok and is_sector==true
 return resolved
end

-- OFFSET as {x,y,z} in metres, or nil for none (0, an empty list, nothing).
local function offset_of(value)
 if type(value)~='table' or #value<3 then
  return nil
 end
 return {x=tonumber(value[1]) or 0,y=tonumber(value[2]) or 0,z=tonumber(value[3]) or 0}
end

local function flags_of(value)
 local flags={}
 for word in tostring(value or ''):gmatch('%a+') do
  flags[word]=true
 end
 return flags
end

-- The course's component as digits, 'none' when this client's player has no course.
local function guidance_digits(env)
 if not env.GetActiveGuidanceMissionComponent then
  return 'none'
 end
 local ok,component=pcall(env.GetActiveGuidanceMissionComponent)
 if not ok or component==nil then
  return 'none'
 end
 local digits=lua_digits(env,component)
 if digits=='0' then
  return 'none'
 end
 return digits
end

-- A component's sector as digits (component: a Lua ID).
local function sector_of(env,component)
 local sector=read(env,component,'sectorid')
 if sector==nil then
  return '0'
 end
 return lua_digits(env,sector)
end

-- The leg's distance in metres, or nil while the ship is in another sector than the target (the plots' approach
-- checks want the same sector too); and whether the ship is in the target sector (a sector target).
local function measure(tools,leg,ship)
 local env=tools.env
 local ship_sector=sector_of(env,env.ConvertStringToLuaID(plain(ship)))
 if not leg.target.sector then
  if ship_sector~=sector_of(env,leg.target.lua) then
   return nil,false
  end
  local ok,distance=pcall(tools.C.GetDistanceBetween,ship,leg.target.id)
  distance=ok and tonumber(distance) or -1
  if distance<0 then
   return nil,false
  end
  return distance,false
 end
 if ship_sector~=leg.target.digits then
  return nil,false
 end
 local ok,position=pcall(tools.C.GetObjectPositionInSector,ship)
 if not ok or position==nil then
  return nil,true
 end
 local offset=leg.offset or {x=0,y=0,z=0}
 local dx=position.x-offset.x
 local dy=position.y-offset.y
 local dz=position.z-offset.z
 return math.sqrt(dx*dx+dy*dy+dz*dz),true
end

local function arrived(leg,distance,in_sector)
 if leg.target.sector and not leg.offset then
  return in_sector
 end
 return distance~=nil and distance<=leg.near
end

local function tail(tools,leg,distance)
 local shown='-'
 if distance then
  shown=tostring(math.floor(distance))
 end
 return ' distance='..shown..' guidance='..guidance_digits(tools.env)..' asked='..leg.asked
end

-- The map's Plot course for the leg (the offset in the target's frame).
local function plot(tools,leg)
 local offset=leg.offset or {x=0,y=0,z=0}
 tools.C.SetGuidance(leg.target.id,ffi.new('UIPosRot',{x=offset.x,y=offset.y,z=offset.z}))
 leg.plotted=true
end

-- The autopilot: to an object as the map's "Autopilot", to a place by Shift+A to the course.
local function ask_autopilot(tools,leg)
 if leg.target.sector then
  tools.C.ToggleAutoPilot(false)
 else
  tools.env.StartAutoPilot(leg.target.lua)
 end
 leg.asked=leg.asked+1
 leg.idle=0
 leg.travel_asked=false
end

-- Travel mode once per autopilot start on a long leg (flag 'travel'), when X4 offers it to the ship.
local function want_travel(tools,leg,distance,ship)
 if not leg.flags.travel or leg.travel_asked then
  return false
 end
 if distance~=nil and distance<=M.TRAVEL_MODE_FROM then
  return false
 end
 local ok,activity=pcall(tools.env.GetPlayerActivity)
 if ok and activity=='travel' then
  return false
 end
 local can,offered=pcall(tools.C.CanStartTravelMode,ship)
 return can and offered==true
end

-- Remove course ('end'): the course ends and the autopilot stops, where they are.
local function end_course(tools)
 local had=guidance_digits(tools.env)
 if had~='none' then
  tools.C.EndGuidance()
 end
 local flying=tools.C.IsAutoPilotActive()
 if flying then
  tools.env.StopAutoPilot()
 end
 M.travel_leg=nil
 return 'ended guidance='..had..' autopilot='..tostring(flying)
end

-- The leg for this call: the last one when TARGET and OFFSET are the same, else a new one.
local function leg_for(entry,tools,ship)
 local offset=offset_of(entry[4])
 local key=tostring(entry[3])
 if offset then
  key=key..'|'..offset.x..'/'..offset.y..'/'..offset.z
 end
 local leg=M.travel_leg
 if leg and leg.key==key then
  return leg
 end
 local target,why=resolve(tools,entry[3],ship)
 if not target then
  error('go: '..tostring(why))
 end
 if target.digits==plain(ship) then
  error('go: no course to the own ship')   -- as the map's Plot course refuses it
 end
 local near=tonumber(entry[5]) or 0
 if near<=0 then
  near=target.sector and M.TRAVEL_NEAR_PLACE or M.TRAVEL_NEAR_OBJECT
 end
 leg={key=key,target=target,offset=offset,near=near,flags=flags_of(entry[6]),plotted=false,asked=0,idle=0,
  travel_asked=false}
 M.travel_leg=leg
 return leg
end

-- At the arrival: the autopilot stops and the course ends (flag 'keep': both stay).
local function arrive(tools,leg,distance)
 local words='arrived'
 if not leg.flags.keep then
  if tools.C.IsAutoPilotActive() then
   tools.env.StopAutoPilot()
   words=words..' stop'
  end
  if guidance_digits(tools.env)~='none' then
   tools.C.EndGuidance()
   words=words..' course_removed'
  end
 end
 return words..tail(tools,leg,distance)
end

-- The first call of a leg: the course, and for an object the autopilot at once (StartAutoPilot takes a new target
-- while it flies); for a place an autopilot flying elsewhere is stopped first, since Shift+A while it flies turns it
-- off (and in a session a moved course does not turn a flying autopilot: native_gate_player_guidance.xml).
local function first_call(tools,leg,distance)
 plot(tools,leg)
 if not leg.target.sector then
  ask_autopilot(tools,leg)
  return 'plotted autopilot'..tail(tools,leg,distance)
 end
 if tools.C.IsAutoPilotActive() then
  tools.env.StopAutoPilot()
  return 'plotted stop'..tail(tools,leg,distance)
 end
 return 'plotted'..tail(tools,leg,distance)
end

-- A later call while the ship is not there yet.
local function next_call(tools,leg,distance,ship)
 if tools.C.IsAutoPilotActive() then
  leg.idle=0
  if want_travel(tools,leg,distance,ship) then
   tools.C.StartPlayerActivity('travel')
   leg.travel_asked=true
   return 'flying travel'..tail(tools,leg,distance)
  end
  return 'flying'..tail(tools,leg,distance)
 end
 -- a course to a place that ended short of NEAR (X4's own arrival check is nearer than ours, or it was removed): again
 if leg.target.sector and guidance_digits(tools.env)=='none' then
  plot(tools,leg)
  return 'plotted again'..tail(tools,leg,distance)
 end
 if leg.asked==0 then
  ask_autopilot(tools,leg)
  return 'autopilot'..tail(tools,leg,distance)
 end
 leg.idle=leg.idle+1
 if leg.idle<M.TRAVEL_ASK_AGAIN then
  return 'stopped'..tail(tools,leg,distance)
 end
 ask_autopilot(tools,leg)
 return 'again'..tail(tools,leg,distance)
end

function M.travel_go(entry,tools)
 if entry[3]=='end' then
  return end_course(tools)
 end
 local ship=tools.C.GetPlayerOccupiedShipID()
 if tonumber(ship)==0 then
  return 'no_ship'
 end
 local leg=leg_for(entry,tools,ship)
 local distance,in_sector=measure(tools,leg,ship)
 if arrived(leg,distance,in_sector) then
  return arrive(tools,leg,distance)
 end
 if not leg.plotted then
  return first_call(tools,leg,distance)
 end
 return next_call(tools,leg,distance,ship)
end

M.op{name='go',scoped=true,call=M.travel_go}
