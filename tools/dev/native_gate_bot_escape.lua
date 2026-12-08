-- The escape (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 80, before the hunt at 90 and
-- every built-in): an objective that asks the player to get away ("Escape the patrol" and "Escape from the station" of
-- story_covert_operations, "Safe position" of story_diplomacy_intro Pt2, "Manouevre out of minefield" of
-- GM_Rescue_Ship_2 in TELADI_GUILD_Remove_Obstacles, objective.retreat "To a Safe Distance" of story_paranid, "Flee from
-- the system", "Retreat to the Outpost", "Escape through" ...). Most of them name no target and end on a distance check
-- of MD (25 to 50 km from the station or the ships, or another sector), so the built-ins stood still there (the place
-- rule toggles an autopilot that has no guidance) or, worse, the hunt and the fight closed in on the pursuers. A person
-- turns away, boosts and engages the travel drive, and does not stop to fight; so does the bot (the guns stay off):
--   docked          the undock (UndockPlayerShip, the stock undock button's call)
--   way guidance    the objective names a place, or an object to flee to: the autopilot to the guidance (Shift+A,
--                   ToggleAutoPilot), then the travel drive (StartPlayerActivity 'travel', the interact menu's call)
--   way away        the autopilot (StartAutoPilot, the interact menu's "Fly to") to the gate, highway gate or station of
--                   the sector that lies farthest on the side away from the threats (hostile ships, mines near, an
--                   object the objective says to get away from; with none, onward from where the escape began; a gate
--                   first: another sector ends most escapes), then the travel drive
--   way boost       the autopilot off, the boost key held (flight key, X4's boost state), then the throttle up (taps
--                   of accelerate, as close_in) and the travel drive: the ship goes on straight ahead (after the away
--                   flight it faces the gate it stopped at)
-- Not taken in a spacesuit (GetPlayerOccupiedShipID gives the suit: the prison escape of the pirate2 start, a retreat
-- begun at a hatch): a person goes back to the ship or walks, which is the suit and walk rules' part. An objective
-- whose object is the player's own ship (story_thefan's retreat on $playership, pirate2's escape ship once aboard)
-- names no place: its ways are those of an escape without a target.
-- Feedback: a way after which the ship has not moved M.BOT_ESCAPE_MOVED metres (nor changed sector, nor flown at
-- M.BOT_ESCAPE_SPEED m/s or more under the autopilot: a slow or turning ship under a working autopilot is moving) for
-- M.BOT_TRY_READINGS readings in a row makes room for the next one, in a cycle. State in ctx.state.escape_*.
-- Every world-changing call is one the bot already makes as a person's (captured by the UI replay); the reads
-- (GetContainedObjectsByOwner, GetComponentData, IsComponentClass, GetDistanceBetween, GetObjectPositionInSector,
-- GetPlayerSpeed, GetPlayerActivity, CanStartTravelMode) only decide.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

if not pcall(ffi.typeof,'UIPosRot') then
 pcall(ffi.cdef,'typedef struct {float x,y,z,yaw,pitch,roll;} UIPosRot;')
end
for _,line in ipairs({'typedef uint64_t UniverseID;','UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'bool CanStartTravelMode(UniverseID objectid);','bool IsAutoPilotActive(void);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_ESCAPE_MOVED=300          -- metres the ship must move between two readings (or change sector) to be getting away
M.BOT_ESCAPE_SPEED=20           -- m/s (GetPlayerSpeed's actual speed) under the autopilot that also counts as moving
M.BOT_ESCAPE_THREAT_RANGE=40000 -- metres: hostile ships nearer than this are what the ship flees from
M.BOT_ESCAPE_MINE_RANGE=6000    -- metres: mines nearer than this are fled from whoever owns them
M.BOT_ESCAPE_MIN_LEG=3000       -- metres: a destination nearer than this is no way out
M.BOT_ESCAPE_AWAY_COS=0.3       -- a destination must lie this much on the side away from the threats (cosine)
M.BOT_ESCAPE_ONWARD=1000        -- metres from the escape's start before "onward" gives a direction without threats
M.BOT_ESCAPE_BOOST_KEY=0x11     -- X4's boost input state (players/input/pilot_native.h; in the stock replay set)
M.BOT_ESCAPE_BOOST_TICKS=60     -- ticks the boost key is held
M.BOT_ESCAPE_TRAVEL_AGAIN=5     -- readings without the travel drive before it is asked again on the same way
-- What an escape objective says (its text or its step's action text, lower case): words and phrases.
M.BOT_ESCAPE_PHRASES={'escape','flee','retreat','evade','get away','safe distance','safe position','out of minefield',
 'out of the minefield','leave minefield','leave the minefield','leave the area'}
-- Not an escape although a phrase may be in the text ("Protect: Escape Pods", "Disembark: Leave ship" ...). Craft and
-- research objectives belong by their type to the rules of the same order 80 (native_gate_bot_craft.lua,
-- native_gate_bot_research.lua), never to this one: no name decides between them.
M.BOT_ESCAPE_NOT_TYPES={protect=true,defend=true,escort=true,talkto=true,disembark=true,undock=true,embark=true,
 usespacesuit=true,dockat=true,pickup=true,collect=true,destroy=true,kill=true,attack=true,scan=true,craft=true,
 research=true}
M.BOT_ESCAPE_NOT_PHRASES={' escape pod'}
-- An object target the text says to get away from (the others are where the escape goes: "Retreat to the Outpost").
M.BOT_ESCAPE_FROM_PHRASES={' safe distance ',' get away ',' away from ',' from '}
-- Whose objects are looked at (threats, ways out): every faction of the libraries, and 'ownerless' (where jump gates
-- and highway gates are expected; which owner X4 gives them is not proven live: without them the stations remain).
M.BOT_ESCAPE_FACTIONS={'ownerless','xenon','khaak','scaleplate','buccaneers','yaki','fallensplit','loanshark','smuggler',
 'scavenger','outlaw','criminal','holyorderfanatic','alliance','antigone','argon','boron','court','freesplit','hatikvah',
 'holyorder','kaori','ministry','paranid','pioneers','split','teladi','terran','trinity'}
M.BOT_ESCAPE_GATES={gate=true,highwayentrygate=true}

local function has_phrase(text,list)
 for _,phrase in ipairs(list) do
  if text:find(phrase,1,true) then
   return true
  end
 end
 return false
end

-- The objective's text and its step's action text as words: lower case, punctuation as blanks, one blank between
-- words and one at each end, so that a phrase is found as whole words (' flee ' is not in ' fleet ').
local function objective_words(ctx)
 local text=tostring(ctx.text or '')..' '..tostring(ctx.objective_action_text or '')
 local words=text:lower():gsub('[%p%s]+',' ')
 return ' '..words..' '
end

-- Whether a whole-word phrase of the list is in the words.
local function has_words(words,list)
 for _,phrase in ipairs(list) do
  if words:find(' '..phrase..' ',1,true) then
   return true
  end
 end
 return false
end

-- Whether the player flies a spacesuit (the occupied "ship" is the suit).
local function in_suit(ctx)
 local ok,suit=pcall(function()
  return ctx.C.IsComponentClass(ctx.ship,'spacesuit')
 end)
 return ok and suit==true
end

-- Whether the objective's object is the player's own ship (no place to flee to, nothing to get away from).
local function target_is_own(ctx)
 return ctx.target_id~='0' and ctx.target_id==ctx.plain(ctx.ship)
end

-- Whether the current objective asks the player to get away (in a ship: an escape on foot or in a suit is no flight).
function M.escape_is(ctx)
 if not ctx.has_ship or in_suit(ctx) then
  return false
 end
 local kind=tostring(ctx.objective_type or '')
 if kind=='retreat' then
  return true
 end
 if M.BOT_ESCAPE_NOT_TYPES[kind] then
  return false
 end
 local words=objective_words(ctx)
 if has_phrase(words,M.BOT_ESCAPE_NOT_PHRASES) then
  return false
 end
 return has_words(words,M.BOT_ESCAPE_PHRASES)
end

-- A position in its sector {x, y, z} (nil when it cannot be read).
local function position(ctx,id)
 local ok,pos=pcall(ctx.C.GetObjectPositionInSector,id)
 if not ok or pos==nil then
  return nil
 end
 local x=tonumber(pos.x)
 local y=tonumber(pos.y)
 local z=tonumber(pos.z)
 if not (x and y and z) then
  return nil
 end
 return {x=x,y=y,z=z}
end
local function minus(a,b)
 return {x=a.x-b.x,y=a.y-b.y,z=a.z-b.z}
end
local function length(v)
 return math.sqrt(v.x*v.x+v.y*v.y+v.z*v.z)
end

-- Every object of the player's sector (by owner, as the map lists them): {id, lua, digits}.
local function sector_objects(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return {},nil
 end
 local out={}
 local seen={[ctx.plain(ctx.ship)]=true}
 for _,faction in ipairs(M.BOT_ESCAPE_FACTIONS) do
  local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,faction,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
   if not seen[digits] then
    seen[digits]=true
    out[#out+1]={id=ctx.u64(digits),lua=object,digits=digits}
   end
  end
 end
 return out,sector
end

-- What the ship flees from: hostile ships within M.BOT_ESCAPE_THREAT_RANGE, mines within M.BOT_ESCAPE_MINE_RANGE, and
-- the objective's object when the text says to get away from it. Also the ways out: gates and stations.
function M.escape_survey(ctx,away_from_target)
 local objects,sector=sector_objects(ctx)
 local threats={}
 local exits={}
 for _,object in ipairs(objects) do
  local C=ctx.C
  if C.IsComponentClass(object.id,'mine') then
   local distance=C.GetDistanceBetween(ctx.ship,object.id)
   if distance>=0 and distance<=M.BOT_ESCAPE_MINE_RANGE then
    threats[#threats+1]=object
   end
  elseif C.IsComponentClass(object.id,'ship') and not C.IsComponentClass(object.id,'spacesuit') then
   local read,enemy=pcall(ctx.env.GetComponentData,object.lua,'isenemy')
   if read and enemy==true then
    local distance=C.GetDistanceBetween(ctx.ship,object.id)
    if distance>=0 and distance<=M.BOT_ESCAPE_THREAT_RANGE then
     threats[#threats+1]=object
    end
   end
  else
   for class in pairs(M.BOT_ESCAPE_GATES) do
    if C.IsComponentClass(object.id,class) then
     object.gate=true
     object.class=class
    end
   end
   if not object.gate and C.IsComponentClass(object.id,'station') then
    object.class='station'
   end
   if object.class then
    exits[#exits+1]=object
   end
  end
 end
 if away_from_target and ctx.target_id~='0' then
  threats[#threats+1]={id=ctx.target,lua=ctx.target_lua,digits=ctx.target_id}
 end
 return threats,exits,sector
end

-- The direction to flee in: from the threats' centre to the ship, or (no threats) onward from the escape's start once
-- the ship is M.BOT_ESCAPE_ONWARD metres from it; nil when there is none.
local function flee_direction(ctx,threats,here,anchor)
 if not here then
  return nil
 end
 local direction
 local centre={x=0,y=0,z=0}
 local counted=0
 for _,threat in ipairs(threats) do
  local spot=position(ctx,threat.id)
  if spot then
   centre.x=centre.x+spot.x
   centre.y=centre.y+spot.y
   centre.z=centre.z+spot.z
   counted=counted+1
  end
 end
 if counted>0 then
  centre={x=centre.x/counted,y=centre.y/counted,z=centre.z/counted}
  direction=minus(here,centre)
 elseif anchor and length(minus(here,anchor))>=M.BOT_ESCAPE_ONWARD then
  direction=minus(here,anchor)
 end
 if direction and length(direction)<1 then
  return nil
 end
 return direction
end

local GATE_RANK=10          -- a gate before any station, whatever their cosines (another sector ends most escapes)
local NEAREST_SCALE=1e-9    -- without a direction: the nearer gate ranks higher, by a hair

-- A way out's rank (higher is better), or nil when it is no way out: too near, or not on the side away.
local function exit_rank(way_out,leg,distance,direction)
 if distance<M.BOT_ESCAPE_MIN_LEG then
  return nil
 end
 local base=way_out.gate and GATE_RANK or 0
 if direction then
  local dot=leg.x*direction.x+leg.y*direction.y+leg.z*direction.z
  local cosine=dot/(distance*length(direction))
  if cosine<M.BOT_ESCAPE_AWAY_COS then
   return nil
  end
  return base+cosine
 end
 if way_out.gate then
  return base-distance*NEAREST_SCALE
 end
 return nil
end

-- The way out: the gate (else the station) that lies best on the side away from the threats' centre, or onward from
-- the escape's start, or (no direction at all) the nearest gate. nil when there is none.
function M.escape_pick(ctx,threats,exits,here,anchor)
 local direction=flee_direction(ctx,threats,here,anchor)
 local best
 for _,way_out in ipairs(exits) do
  local spot=here and position(ctx,way_out.id)
  if spot then
   local leg=minus(spot,here)
   local distance=length(leg)
   local rank=exit_rank(way_out,leg,distance,direction)
   if rank and (not best or rank>best.rank) then
    best={id=way_out.id,lua=way_out.lua,digits=way_out.digits,class=way_out.class,distance=distance,rank=rank}
   end
  end
 end
 return best
end

-- The travel drive, as the interact menu engages it (StartPlayerActivity 'travel'), once per way and again after
-- M.BOT_ESCAPE_TRAVEL_AGAIN readings without it.
local function travel(ctx,prefix)
 local state=ctx.state
 local env=ctx.env
 local on=false
 if env.GetPlayerSpeed then
  local ok,_,_,_,_,mode=pcall(env.GetPlayerSpeed)
  on=ok and mode==true
 end
 if not on and env.GetPlayerActivity then
  local ok,activity=pcall(env.GetPlayerActivity)
  on=ok and activity=='travel'
 end
 if on then
  state.escape_travel_wait=0
  return prefix..' travel_on'
 end
 local ok,can=pcall(ctx.C.CanStartTravelMode,ctx.ship)
 if ok and can==false then
  return prefix..' no_travel'
 end
 state.escape_travel_wait=(state.escape_travel_wait or 0)+1
 if not state.escape_travel_asked or state.escape_travel_wait>M.BOT_ESCAPE_TRAVEL_AGAIN then
  state.escape_travel_asked=true
  state.escape_travel_wait=0
  ctx.C.StartPlayerActivity('travel')
  return prefix..' travel'
 end
 return prefix..' flying'
end

local function boosting(ctx)
 if not ctx.env.GetPlayerSpeed then
  return false
 end
 local ok,_,_,_,boost=pcall(ctx.env.GetPlayerSpeed)
 return ok and boost==true
end

-- The actual speed in m/s (GetPlayerSpeed's third value), 0 when it cannot be read.
local function speed(ctx)
 if not ctx.env.GetPlayerSpeed then
  return 0
 end
 local ok,_,_,per_second=pcall(ctx.env.GetPlayerSpeed)
 return ok and tonumber(per_second) or 0
end

-- The ways of this escape, in the order they are tried.
local function ways_of(ctx,away_from_target)
 if ctx.target_id~='0' and not away_from_target and not target_is_own(ctx) then
  return {'guidance','away','boost'}
 end
 return {'away','boost'}
end

-- A new way: nothing of the last one is kept but the count of tries.
local function start_way(state,index)
 state.escape_way=index
 state.escape_still=0
 state.escape_started=false
 state.escape_dest=nil
 state.escape_follow=nil
 state.escape_travel_asked=nil
 state.escape_travel_wait=0
 state.escape_taps=0
end
local function next_way(state)
 start_way(state,state.escape_way%#state.escape_ways+1)
 state.escape_tries=state.escape_tries+1
end

-- A new escape objective (another mission, text or target): its ways from the first.
local function begin_escape(ctx,key,away_from_target)
 local state=ctx.state
 state.escape_key=key
 state.escape_ways=ways_of(ctx,away_from_target)
 state.escape_tries=0
 state.escape_pos=nil
 state.escape_sector=nil
 state.escape_anchor=nil
 start_way(state,1)
end

-- Feedback, once per reading: a way under which the ship has not moved M.BOT_ESCAPE_MOVED metres since the last
-- reading (nor changed sector) for M.BOT_TRY_READINGS readings makes room for the next way.
local function feedback(ctx,here,sector)
 local state=ctx.state
 local other_sector=state.escape_sector~=nil and sector~=nil and tostring(sector)~=tostring(state.escape_sector)
 if state.escape_started then
  local moved=other_sector or
   (here~=nil and state.escape_pos~=nil and length(minus(here,state.escape_pos))>=M.BOT_ESCAPE_MOVED) or
   (ctx.C.IsAutoPilotActive() and speed(ctx)>=M.BOT_ESCAPE_SPEED)
  if moved then
   state.escape_still=0
  else
   state.escape_still=state.escape_still+1
  end
  if state.escape_still>=M.BOT_TRY_READINGS then
   next_way(state)
  end
 end
 if other_sector or state.escape_anchor==nil then
  state.escape_anchor=here     -- where the escape began (again in another sector: positions are the sector's)
 end
 state.escape_pos=here
 state.escape_sector=sector
end

-- Way guidance: the autopilot to the guidance (Shift+A), once; flying, the travel drive.
local function way_guidance(ctx)
 local state=ctx.state
 if ctx.kind=='object' and ctx.near then
  state.escape_started=false
  return 'escape guidance arrived'
 end
 if ctx.C.IsAutoPilotActive() then
  state.escape_started=true
  return travel(ctx,'escape guidance')
 end
 if state.escape_started then
  return 'escape guidance stopped'
 end
 state.escape_started=true
 ctx.C.ToggleAutoPilot(false)
 return 'escape guidance autopilot'
end

-- Way away: the autopilot to the way out, once; flying, the travel drive. nil when there is no way out.
local function way_away(ctx,threats,exits,here)
 local state=ctx.state
 if not state.escape_dest then
  state.escape_dest=M.escape_pick(ctx,threats,exits,here,state.escape_anchor)
  if not state.escape_dest then
   return nil
  end
 end
 local dest=state.escape_dest
 local label='escape away '..dest.class..' '..dest.digits
 if ctx.C.IsAutoPilotActive() and state.escape_follow==dest.digits then
  return travel(ctx,label)
 end
 if state.escape_follow==dest.digits then
  return label..' stopped'
 end
 state.escape_follow=dest.digits
 state.escape_started=true
 ctx.env.StartAutoPilot(dest.lua)
 return label..' '..math.floor(dest.distance)
end

-- Way boost: the autopilot off, the boost key held, then the throttle up (one tap of accelerate a reading, up to
-- M.BOT_TAPS: after StopAutoPilot the speed setpoint may be 0) and the travel drive (straight ahead).
local function way_boost(ctx)
 local state=ctx.state
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  state.follow=nil
 end
 if not state.escape_started then
  state.escape_started=true
  -- held longer than a throttle tap: the module's tap with its own length (the bot's step and stop let it go)
  ctx.tap(M.BOT_ESCAPE_BOOST_KEY,M.BOT_ESCAPE_BOOST_TICKS)
  return 'escape boost'
 end
 if boosting(ctx) then
  return 'escape boost holding'
 end
 local prefix='escape boost'
 if (state.escape_taps or 0)<M.BOT_TAPS then
  ctx.tap(M.BOT_KEY_ACCELERATE)    -- lets the boost key go first (one flight key at a time)
  state.escape_taps=(state.escape_taps or 0)+1
  prefix=prefix..' accelerate taps='..state.escape_taps
 end
 return travel(ctx,prefix)
end

local function undock(ctx)
 ctx.state.docked_at=nil
 local answer=X4LAN_MISSION_BOT.undock(ctx)
 if answer==nil then
  return 'escape undock nil'
 end
 if type(answer)~='string' then
  answer=ffi.string(answer)
 end
 return 'escape undock '..answer
end

M.rule{name='escape',order=80,
 when=function(ctx)
  return M.escape_is(ctx)
 end,
 act=function(ctx)
  local state=ctx.state
  ctx.guns(false)      -- never stop to fight
  local away_from_target=ctx.kind=='object' and not target_is_own(ctx) and
   has_phrase(objective_words(ctx),M.BOT_ESCAPE_FROM_PHRASES)
  local key=ctx.mission.id..'|'..tostring(ctx.text)..'|'..ctx.target_id
  if state.escape_key~=key then
   begin_escape(ctx,key,away_from_target)
  end
  if ctx.is_docked() then
   return undock(ctx)
  end
  local threats,exits,sector=M.escape_survey(ctx,away_from_target)
  local here=position(ctx,ctx.ship)
  feedback(ctx,here,sector)
  local action
  local note=''
  local way=state.escape_ways[state.escape_way]
  if way=='guidance' then
   action=way_guidance(ctx)
  elseif way=='away' then
   action=way_away(ctx,threats,exits,here)
   if not action then
    next_way(state)
    note=' no_way_out'
   end
  end
  if not action then
   action=way_boost(ctx)
  end
  return action..' threats='..#threats..' way='..state.escape_way..'/'..#state.escape_ways..note
 end}
