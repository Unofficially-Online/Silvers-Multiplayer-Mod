-- The hunt (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; rule order 90, before the
-- guidance flight): a fight objective that names no target object ("Destroy: Xenon (Any ship)" of
-- GM_Destroy_RarelyOnSight, live 23 Nov: the bot flew the guidance and stood there for two minutes with nothing to
-- shoot). A person reads the briefing's opposing faction, looks at the radar and picks the nearest ship of that
-- faction; so does the bot (all reads: GetContainedObjectsByOwner, GetComponentData):
--   prey      in the player's own sector, the nearest ship of the mission's opposing faction (ctx.targeting_opposing of
--             the targeting reader, native_gate_bot_targeting.lua; any distance, hostile or not: its kills are what the
--             mission counts), of the macro the step's encyclopedia link names (ctx.targeting_macro) when it names one;
--             with no faction named, the nearest ship the player is hostile with within M.BOT_HUNT_RANGE
--   traffic   after a step that sent the ship to a station (GM_KillMasstraffic: fly to the station, then "destroy"
--             without a target), the mass traffic (ismasstraffic) within M.BOT_HUNT_ANCHOR_RANGE of that station comes
--             first: the opposing faction's when one is named (the civilian texts), else hostile ones (criminal); with
--             none there, only hostile ships near that station (a person does not shoot the station's own police for
--             nothing, and the kills count only within 15 km of it: LeftLocation brings step 1 back); with a faction
--             named and no such station, its mass traffic comes first anywhere in the sector
--   wait      that station in the player's sector and no prey near it: the ship stays by the station (the autopilot
--             back to it when it is farther than M.BOT_HUNT_ANCHOR_RANGE, else guns off and still) until traffic
--             comes; it never hops away from it (the kills count there only, and traffic arrives over time)
--   hop       no prey in this sector, no station of a step before in this sector, and a faction named: the nearest
--             sector that faction owns and the player knows (GetSectorsByOwner, IsKnownToPlayer; nearest by
--             GetDistanceBetween where X4 answers it) is reached by the autopilot to one of that faction's objects there
--             (a station first: it stays put), as a person flies to the faction's space; a sector reached without prey,
--             or that the autopilot does not take the ship to in M.BOT_HUNT_HOP_TRIES asks, is left for the next
-- reader hunt (order 30, after the targeting reader at 20, whose opposing faction and macro it uses): notes the station
--   of every object step (ctx.state.hunt_anchor, kept across readings, so that the anchor is known whichever rule
--   answers that step), keeps the hop's bookkeeping, and on a hunt step chooses one of ctx.hunt_prey, ctx.hunt_wait
--   (the anchor to stay by) and ctx.hunt_hop; row word hunt=<prey digits>|wait|hop. The rule's when() only reads them.
-- The fight itself is the targeting's (M.targeting_engage: per-target reset, match speed, per-target feedback). The
-- rule's act records the prey it engages in ctx.state.hunt_prey: the collect reader takes it at the next reading and
-- opens its loot window when that prey has left the world.
-- Nothing to hunt: the rule stands aside and the guidance flight (rule place) answers. A place objective WITH a target
-- (a sector or zone to fly to) is the guidance's unless the active objective is a fight (objective type destroy ...).
-- Prey within the guard's leash of a protected object, or the protected object itself, is the guard's (rule guard_prey,
-- order 89, native_gate_bot_guard.lua, by M.guard_owns): the rule stands aside, and the guard fights that prey with its
-- line check (the review's mocked probe of 24 Nov: a hostile 120 m from WE_Distress_Call's container was shot without
-- one).
-- Owner: since 23 Nov this file belongs to the fight targeting (backlog fight_targeting, native_gate_bot_targeting.lua);
-- its reader and rule use M.targeting_* of that file at reading time.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'bool IsKnownToPlayer(UniverseID componentid);',
  'uint32_t GetNumSectorsByOwner(const char* factionid);',
  'uint32_t GetSectorsByOwner(UniverseID* result, uint32_t resultlen, const char* factionid);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_HUNT_RANGE=60000          -- metres: a hostile ship farther than this in the sector is left to the guidance
M.BOT_HUNT_ANCHOR_RANGE=12000   -- metres from the station of the step before: GM_KillMasstraffic's radius
M.BOT_HUNT_HOP_TRIES=3          -- autopilot asks towards one sector before it is left for the next
M.BOT_HUNT_NO_DISTANCE=1e12     -- the rank of a sector whose distance X4 does not answer: after every answered one
-- every faction of the game's libraries but the player's own and the ones nobody fights (isenemy decides the rest)
M.BOT_HUNT_FACTIONS={'xenon','khaak','scaleplate','buccaneers','yaki','fallensplit','loanshark','smuggler','scavenger',
 'outlaw','criminal','holyorderfanatic','alliance','antigone','argon','boron','court','freesplit','hatikvah','holyorder',
 'kaori','ministry','paranid','pioneers','split','teladi','terran','trinity'}
M.BOT_HUNT_FACTION_SET={}
for _,faction in ipairs(M.BOT_HUNT_FACTIONS) do
 M.BOT_HUNT_FACTION_SET[faction]=true
end

local function same_id(first,second)
 return first~=nil and second~=nil and (first==second or tostring(first)==tostring(second))
end

-- The player's sector (a Lua ID), or nil.
local function own_sector(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if ok then
  return sector
 end
 return nil
end

-- The player's sector as decimal digits ('' when it cannot be read).
local function own_sector_digits(ctx)
 local sector=own_sector(ctx)
 if not sector then
  return ''
 end
 local ok,id=pcall(ctx.env.ConvertIDTo64Bit,sector)
 if not ok then
  return ''
 end
 return ctx.plain(id)
end

-- The station of this mission's last step that had one (GM_KillMasstraffic's step 1), kept in the bot's state.
local function note_anchor(ctx)
 local state=ctx.state
 if ctx.class=='station' then
  state.hunt_anchor={mission=ctx.mission.id,id=ctx.target,digits=ctx.target_id}
 end
end
local function anchor_of(ctx,sector)
 local anchor=ctx.state.hunt_anchor
 if not anchor or anchor.mission~=ctx.mission.id then
  return nil
 end
 local ok,anchor_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(anchor.id),'sectorid')
 if not ok or not same_id(anchor_sector,sector) then
  return nil
 end
 return anchor
end

-- Every ship of the sector the hunt may take: {id, lua, digits, distance, enemy, traffic, near_anchor}.
local function sector_ships(ctx,sector,anchor)
 local C=ctx.C
 local env=ctx.env
 local opposing=ctx.targeting_opposing
 local factions=opposing and {opposing} or M.BOT_HUNT_FACTIONS
 local skipped=M.targeting_skipped or function()
  return false
 end
 local ships={}
 for _,faction in ipairs(factions) do
  local found,objects=pcall(env.GetContainedObjectsByOwner,faction,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local digits=ctx.plain(env.ConvertIDTo64Bit(object))
   local id=ctx.u64(digits)
   local is_ship=C.IsComponentClass(id,'ship') and not C.IsComponentClass(id,'spacesuit')
   if is_ship and not skipped(ctx,digits) then
    local read,enemy,traffic,macro=pcall(env.GetComponentData,object,'isenemy','ismasstraffic','macro')
    local macro_fits=not ctx.targeting_macro or macro==ctx.targeting_macro
    local distance=C.GetDistanceBetween(ctx.ship,id)
    if read and macro_fits and distance>=0 then
     local from_anchor=anchor and C.GetDistanceBetween(anchor.id,id) or -1
     local near_anchor=from_anchor>=0 and from_anchor<=M.BOT_HUNT_ANCHOR_RANGE
     ships[#ships+1]={id=id,lua=object,digits=digits,class='ship',distance=distance,enemy=enemy==true,
      traffic=traffic==true,near_anchor=near_anchor,same=true}
    end
   end
  end
 end
 return ships
end

-- The nearest ship that passes the test (the current prey while it passes and is at most M.TARGETING_KEEP farther).
local function nearest(ctx,ships,passes)
 local best
 local current
 local count=0
 for _,ship in ipairs(ships) do
  if passes(ship) then
   count=count+1
   if not best or ship.distance<best.distance then
    best=ship
   end
   if ship.digits==ctx.state.targeting_target then
    current=ship
   end
  end
 end
 local keep=M.TARGETING_KEEP or 0
 if current and best and current.distance<=best.distance+keep then
  best=current
 end
 if best then
  best.others=count>1
 end
 return best
end

-- The prey in the player's sector: {id=<UniverseID>, lua=<Lua ID>, digits, distance, ...}, or nil.
function M.hunt_find(ctx,anchor)
 local sector=own_sector(ctx)
 if not sector then
  return nil
 end
 if anchor==nil then
  anchor=anchor_of(ctx,sector)
 end
 local ships=sector_ships(ctx,sector,anchor)
 local opposing=ctx.targeting_opposing
 if anchor then
  local traffic=nearest(ctx,ships,function(ship)
   return ship.traffic and ship.near_anchor and (opposing~=nil or ship.enemy)
  end)
  if traffic then
   return traffic
  end
  return nearest(ctx,ships,function(ship)
   return ship.enemy and ship.near_anchor
  end)
 end
 if opposing then
  -- the faction's mass traffic first (it counts as the faction's, and GM_KillMasstraffic's civilian texts want it
  -- even when the station step was skipped), then any of its ships
  local traffic=nearest(ctx,ships,function(ship)
   return ship.traffic
  end)
  if traffic then
   return traffic
  end
  return nearest(ctx,ships,function()
   return true
  end)
 end
 return nearest(ctx,ships,function(ship)
  return ship.enemy and ship.distance<=M.BOT_HUNT_RANGE
 end)
end

-- The sectors a faction owns (UniverseIDs), as the encyclopedia and the diplomacy menu list them.
local function sectors_of(ctx,faction)
 local C=ctx.C
 local ok,count=pcall(C.GetNumSectorsByOwner,faction)
 count=ok and tonumber(count) or 0
 if count<=0 then
  return {}
 end
 local buffer=ffi.new('UniverseID[?]',count)
 local ok2,filled=pcall(C.GetSectorsByOwner,buffer,count,faction)
 if not ok2 then
  return {}
 end
 local sectors={}
 for i=0,math.min(tonumber(filled) or 0,count)-1 do
  sectors[#sectors+1]=buffer[i]
 end
 return sectors
end

-- Whether the player knows a component (as the diplomacy menu asks for a faction's sectors); true when X4 does not say.
local function known(ctx,id)
 local ok,answer=pcall(ctx.C.IsKnownToPlayer,id)
 return not (ok and answer==false)
end

-- An object of the faction in that sector for the autopilot to fly to (a station first), or nil.
local function hop_object(ctx,faction,sector_lua)
 local env=ctx.env
 local C=ctx.C
 local found,objects=pcall(env.GetContainedObjectsByOwner,faction,sector_lua)
 local ship
 for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
  local digits=ctx.plain(env.ConvertIDTo64Bit(object))
  local id=ctx.u64(digits)
  if C.IsComponentClass(id,'station') and known(ctx,id) then
   return {lua=object,digits=digits}
  end
  if not ship and C.IsComponentClass(id,'ship') and not C.IsComponentClass(id,'spacesuit') then
   ship={lua=object,digits=digits}
  end
 end
 return ship
end

-- The nearest known sector of the opposing faction to hop to, with an object to fly to: {sector, sector_lua, name,
-- via_lua, via}; nil when no faction is named or none is left.
function M.hunt_hop_find(ctx)
 local faction=ctx.targeting_opposing
 if not faction then
  return nil
 end
 local state=ctx.state
 if state.hunt_hop_mission~=ctx.mission.id or not state.hunt_hopped then
  return nil         -- the hunt reader keeps the bookkeeping
 end
 local here=own_sector_digits(ctx)
 local best
 for _,sector in ipairs(sectors_of(ctx,faction)) do
  local digits=ctx.plain(sector)
  local sector_lua=ctx.lua_id(sector)
  local ok,name=pcall(ctx.env.GetComponentData,sector_lua,'name')
  local usable=digits~=here and not state.hunt_hopped[digits] and known(ctx,sector)
  local via=usable and hop_object(ctx,faction,sector_lua) or nil
  if via then
   local read,distance=pcall(ctx.C.GetDistanceBetween,ctx.ship,sector)
   local rank=(read and tonumber(distance) and distance>=0) and distance or M.BOT_HUNT_NO_DISTANCE
   if state.hunt_hop and state.hunt_hop.sector==digits then
    rank=-1      -- the sector it flies to already stays the choice
   end
   if not best or rank<best.rank then
    best={sector=digits,sector_lua=sector_lua,name=ok and name or digits,via_lua=via.lua,via=via.digits,rank=rank}
   end
  end
 end
 return best
end

-- A sector hopped to and reached without prey is done.
local function note_hop_reached(ctx)
 local state=ctx.state
 local hop=state.hunt_hop
 if hop and state.hunt_hop_mission==ctx.mission.id then
  local here=own_sector_digits(ctx)
  if here==hop.sector then
   state.hunt_hopped[hop.sector]=true
   state.hunt_hop=nil
  end
 end
end

-- The autopilot towards the hop's sector, asked again when it stands; given up after M.BOT_HUNT_HOP_TRIES asks.
local function fly_hop(ctx,hop)
 local state=ctx.state
 local C=ctx.C
 ctx.guns(false)
 if M.targeting_match_off then
  M.targeting_match_off(ctx)
 end
 if not state.hunt_hop or state.hunt_hop.sector~=hop.sector then
  state.hunt_hop=hop
  state.hunt_hop_tries=0
  state.follow=nil
 end
 local words='hunt hop sector='..ctx.word(hop.name)..' via='..hop.via
 if C.IsAutoPilotActive() and state.follow==hop.via then
  return words..' flying'
 end
 state.hunt_hop_tries=state.hunt_hop_tries+1
 if state.hunt_hop_tries>M.BOT_HUNT_HOP_TRIES then
  state.hunt_hopped[hop.sector]=true
  state.hunt_hop=nil
  return words..' given_up'
 end
 state.follow=hop.via
 ctx.env.StartAutoPilot(hop.via_lua)
 return words..' try='..state.hunt_hop_tries
end

-- Stay by the station of the step before: the autopilot back to it when it is out of the counting radius, else still.
local function wait_anchor(ctx,anchor)
 local state=ctx.state
 local C=ctx.C
 ctx.guns(false)
 if M.targeting_match_off then
  M.targeting_match_off(ctx)
 end
 state.hunt_hop=nil
 local distance=tonumber(C.GetDistanceBetween(ctx.ship,anchor.id)) or -1
 local words='hunt wait anchor='..anchor.digits
 if distance>M.BOT_HUNT_ANCHOR_RANGE then
  if not C.IsAutoPilotActive() or state.follow~=anchor.digits then
   state.follow=anchor.digits
   ctx.env.StartAutoPilot(ctx.lua_id(anchor.id))
  end
  return words..' return '..math.floor(distance)
 end
 if C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  state.follow=nil
 end
 return words..' at '..(distance>=0 and math.floor(distance) or '?')
end

-- Whether this reading is a hunt step: a ship, no target object, fight words, an active fight objective.
local function hunt_step(ctx)
 if not (ctx.has_ship and ctx.kind=='place' and ctx.any(ctx.words,M.BOT_FIGHT_WORDS)) then
  return false
 end
 local fight_step=M.targeting_fight_objective and M.targeting_fight_objective(ctx) or false
 local objective_type=tostring(ctx.objective_type or '')
 if tonumber(ctx.target)~=0 and not (fight_step and objective_type~='') then
  return false       -- a place to fly to: the guidance's
 end
 return fight_step
end

M.reader{name='hunt',order=30,read=function(ctx)
 ctx.hunt_prey=nil
 ctx.hunt_wait=nil
 ctx.hunt_hop=nil
 if not M.reading(ctx) then
  return
 end
 if ctx.has_ship and ctx.kind=='object' then
  note_anchor(ctx)
 end
 if not hunt_step(ctx) then
  return
 end
 local state=ctx.state
 if state.hunt_hop_mission~=ctx.mission.id then
  state.hunt_hop_mission=ctx.mission.id
  state.hunt_hopped={}
  state.hunt_hop=nil
 end
 local sector=own_sector(ctx)
 local anchor=sector and anchor_of(ctx,sector) or nil
 ctx.hunt_prey=M.hunt_find(ctx,anchor or false)
 if ctx.hunt_prey then
  ctx.row_extra[#ctx.row_extra+1]='hunt='..ctx.hunt_prey.digits
  return
 end
 if anchor then
  -- the station of the step before is here: the kills count only near it, so no hop away from it
  ctx.hunt_wait=anchor
  ctx.row_extra[#ctx.row_extra+1]='hunt=wait'
  return
 end
 note_hop_reached(ctx)
 ctx.hunt_hop=M.hunt_hop_find(ctx)
 if ctx.hunt_hop then
  ctx.row_extra[#ctx.row_extra+1]='hunt=hop'
 end
end}

M.rule{name='hunt',order=90,
 when=function(ctx)
  -- prey near a protected object (or the protected object itself): the guard's (guard_prey 89, its line check)
  if M.guard_owns and M.guard_owns(ctx) then
   return false
  end
  return ctx.hunt_prey~=nil or ctx.hunt_wait~=nil or ctx.hunt_hop~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local prey=ctx.hunt_prey
  if prey then
   state.hunt_hop=nil
   -- the prey of a reading the hunt answered: the collect reader (native_gate_bot_collect.lua) takes it at the next
   -- reading and opens the loot window when it has left the world (a kill)
   state.hunt_prey=prey
   return M.targeting_engage(ctx,prey,'hunt '..prey.digits)
  end
  if ctx.hunt_wait then
   return wait_anchor(ctx,ctx.hunt_wait)
  end
  return fly_hop(ctx,ctx.hunt_hop)
 end}
