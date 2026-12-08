-- Mining (rules of the mission bot, tools/dev/native_gate_mission_bot.lua): objectives that want a ware mined and
-- collected, the way a person mines.
--
-- Where it comes from: GMC_Assisted_Task (and the guild submissions built on it: ANTIGONE/TELADI_GUILD_Danger_Area,
-- _Help_Trade_Operation, _Increase_Portfolio) ends in RML_Harvest_Resources: an objective.pickup with no target and a
-- progress bar (collected/amount of ore, silicon, ice or nividium), set once the player is in the harvest sector; it
-- counts event_object_collected_ware of the passenger's mining ship inside that sector only (no cheat raises that event:
-- add_cargo does not). Until 23 Nov the bot flew the guidance there and stood still (playbooks: missing:mine_resources).
-- The mining tutorial's step 2 points at an asteroid (objective.custom on a group of asteroids) that is to be mined away;
-- the bot flew to 1.5 km and waited ('near').
--
-- Rules (orders):
--  mining_release    6  the magnet held or the turrets in mining mode while no mining rule answers any more (the mission
--                       moved on): the loot magnet let go and the turrets back to 'defend' (one reading)
--  mining           95  a harvest objective (ctx.kind 'place', X4's objective type pickup or collect, or none read, a
--                       progress bar, a mineable ware named by the objective's text or the briefing): mine it, by the
--                       ways below, the next when the progress stands still. Before place (100): that one would fly a
--                       guidance the objective does not have; after hunt (90), which only takes fight missions.
--  mining_asteroid 350  a target that is an asteroid of a mission that is no fight: mine that asteroid. After approach
--                       (300, which brings the ship within M.BOT_NEAR_RANGE), before fight (400; a destroy mission's
--                       asteroid stays the fight's).
-- The ways of the harvest, in this order when the player's own ship is a miner, else the order ways first:
--  fly    the player flies the ship (X4 gives no orders to the ship the player flies; the capture refuses CreateOrder on
--         a slot's ship): the turrets to mining mode (the docked menu's turret dropdown, SetAllTurretModes), an anchor
--         (the nearest asteroid of the sector, preferring one whose place yields the ware; else the player's own
--         resource probe in the sector) soft-targeted, the autopilot to it, the throttle keys in (ctx.close_in), the guns
--         at it (an S ship's mining laser) and the loot magnet held (the fragments come to the ship). An anchor that
--         leaves the progress where it was for M.BOT_MINING_ANCHOR_READINGS readings is dropped for the next one; after
--         M.BOT_MINING_ANCHORS anchors the next way.
--  order  an own mining ship that is not the player's (the passenger's ship when the player flies another): the
--         interact menu's "Mine" (menu.orderMining: the selectable check, a pilot, room for the ware, the MiningPlayer
--         order) at the nearest place of the sector whose yield of the ware is above the menu's threshold (the map's
--         GetMineablesAtSectorPos, read on a grid around the player's ship). No progress in M.BOT_MINING_ORDER_READINGS
--         readings: the next way.
-- All ways tried: they start again from the first.
--
-- Lockstep: the calls are a person's: SetAllTurretModes (the UI replay's flight family, presentation/ui/replay/ui_replay.h),
-- SetSofttarget, StartAutoPilot / StopAutoPilot, the throttle keys and the aim assist (ctx.close_in, ctx.guns), the loot
-- magnet as the stock input state LOOTMAGNET (0x50, in the stock replay set: players/input/pilot_stock.h
-- pstk_replay_states), and the Lua CreateOrder (the orders family's wrapper in native_gate_ui_replay_core.lua; the
-- menu entry InteractMenu.orderMining is K.UNBLOCKED). Everything else is read only.
-- State (ctx.state): mining_* fields. Row words: 'mine <ware> fly|order ...', 'mine asteroid=<id> ...', 'mine release'.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { float x; float y; float z; } Coord3D;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'typedef struct { const char* wareid; int32_t amount; } YieldInfo;',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'uint32_t GetNumMineablesAtSectorPos(UniverseID sectorid, Coord3D position);',
  'uint32_t GetMineablesAtSectorPos(YieldInfo* result, uint32_t resultlen, UniverseID sectorid, Coord3D position);',
  'bool IsOrderSelectableFor(const char* orderdefid, UniverseID controllableid);',
  'void SetAllTurretModes(UniverseID defensibleid, const char* mode);'}) do
 pcall(ffi.cdef,line)
end

-- The wares a person mines (solid: ore, silicon, ice, nividium; liquid: hydrogen, helium, methane).
M.BOT_MINING_WARES={'ore','silicon','ice','nividium','hydrogen','helium','methane'}
-- X4's objective types (GetActiveObjectiveType) of a harvest: objective.pickup (rml_harvest_resources.xml) and
-- objective.collect (the playbooks of Increase_Portfolio); '' when the reader read none (the text decides then).
M.BOT_MINING_OBJECTIVES={pickup=true,collect=true}
M.BOT_MINING_KEY_MAGNET=0x50          -- the stock input state LOOTMAGNET (players/input/pilot_native.h)
M.BOT_MINING_MODE='mining'            -- the turret modes of the docked menu's dropdown (Helper's turret modes)
M.BOT_MINING_MODE_AFTER='defend'      -- the player faction's default mode (menu_playerinfo's reset)
M.BOT_MINING_ANCHOR_RANGE=40000       -- metres: an asteroid farther from the ship is no anchor
M.BOT_MINING_ANCHOR_LOOK=12           -- the nearest asteroids whose places are read for the ware's yield
M.BOT_MINING_ANCHOR_READINGS=6        -- readings at an anchor without progress before the next anchor
M.BOT_MINING_APPROACH_READINGS=40     -- readings flying to an anchor before it is given up
M.BOT_MINING_ANCHORS=4                -- anchors without progress before the next way
M.BOT_MINING_ORDER_READINGS=30        -- readings after a mining order without progress before the next way
M.BOT_MINING_SCAN_REACH=100000        -- metres around the player's ship the yield grid covers (each way)
M.BOT_MINING_SCAN_STEP=10000
M.BOT_MINING_YIELD_MIN=10             -- the interact menu offers "Mine" above this yield

-- A plain-text pattern of a name, matched as whole words.
local function word_pattern(name)
 return '%f[%w]'..name:lower():gsub('[%^%$%(%)%%%.%[%]%*%+%-%?]','%%%0')..'%f[%W]'
end

-- The mineable ware the objective wants: named by its text, else (an objective X4 calls pickup or collect) a mineable
-- ware of the briefing's (ctx.wares); nil when none.
function M.mining_ware(ctx)
 local text=tostring(ctx.text or ''):lower()
 for _,ware in ipairs(M.BOT_MINING_WARES) do
  local ok,name=pcall(ctx.env.GetWareData,ware,'name')
  if ok and type(name)=='string' and name~='' and text:find(word_pattern(name)) then
   return ware
  end
 end
 if M.BOT_MINING_OBJECTIVES[ctx.objective_type or ''] then
  for _,wanted in ipairs(ctx.wares or {}) do
   for _,ware in ipairs(M.BOT_MINING_WARES) do
    if wanted.ware==ware then
     return ware
    end
   end
  end
 end
 return nil
end

-- A harvest objective: a place, a progress bar, X4's type pickup/collect (or none read) and a mineable ware.
function M.mining_harvest(ctx)
 if not (ctx.has_ship and ctx.kind=='place' and (ctx.maximum or 0)>0) then
  return nil
 end
 if type(M.deploy_mode)=='function' and M.deploy_mode(ctx)=='resource' then
  return nil      -- a find of a mineable ware is the deploy rule's resource search (its probes), not a harvest
 end
 local kind=ctx.objective_type or ''
 if kind~='' and not M.BOT_MINING_OBJECTIVES[kind] then
  return nil
 end
 return M.mining_ware(ctx)
end

-- A target that is an asteroid of a mission that is no fight (the mining tutorial's step 2).
function M.mining_rock(ctx)
 return ctx.has_ship and ctx.kind=='object' and ctx.class=='asteroid' and not ctx.fight
end

-- The loot magnet held or let go (a stock input state: replayed in this player's scope on every client).
local function magnet(ctx,on)
 local state=ctx.state
 if (state.mining_magnet or false)~=on then
  state.mining_magnet=on
  ctx.tools.gate.pilot_stock_inject('state',M.BOT_MINING_KEY_MAGNET,on and 1 or 0)
  return true
 end
 return false
end

-- The ship's turrets to mining mode, once (the docked menu's turret dropdown).
local function turrets(ctx)
 local state=ctx.state
 if not state.mining_turrets then
  state.mining_turrets=true
  ctx.C.SetAllTurretModes(ctx.ship,M.BOT_MINING_MODE)
  return 'turrets='..M.BOT_MINING_MODE
 end
 return nil
end

-- The player's sector: its Lua ID and its UniverseID; nil when unread.
local function sector_of(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return nil
 end
 return sector,ctx.u64(ctx.plain(ctx.env.ConvertIDTo64Bit(sector)))
end

-- What a place of a sector yields: {ware=amount}.
function M.mining_yield(ctx,sector_id,x,y,z)
 local C=ctx.C
 local pos=ffi.new('Coord3D',{x=x,y=y,z=z})
 local n=tonumber(C.GetNumMineablesAtSectorPos(sector_id,pos)) or 0
 local out={}
 if n>0 then
  local buf=ffi.new('YieldInfo[?]',n)
  n=tonumber(C.GetMineablesAtSectorPos(buf,n,sector_id,pos)) or 0
  for i=0,n-1 do
   if buf[i].wareid~=nil then
    out[ffi.string(buf[i].wareid)]=tonumber(buf[i].amount)
   end
  end
 end
 return out
end

-- The nearest place of the player's sector, on a grid around the ship at its height, whose yield of the ware is above
-- the menu's threshold: {x,y,z,amount,distance}, or false.
function M.mining_spot(ctx,ware,sector_id)
 local position=ctx.C.GetObjectPositionInSector(ctx.ship)
 local ship_x=tonumber(position.x) or 0
 local ship_y=tonumber(position.y) or 0
 local ship_z=tonumber(position.z) or 0
 local reach=M.BOT_MINING_SCAN_REACH
 local step=M.BOT_MINING_SCAN_STEP
 local best=false
 for dx=-reach,reach,step do
  for dz=-reach,reach,step do
   local distance=math.sqrt(dx*dx+dz*dz)
   if not best or distance<best.distance then
    local amount=M.mining_yield(ctx,sector_id,ship_x+dx,ship_y,ship_z+dz)[ware]
    if amount and amount>M.BOT_MINING_YIELD_MIN then
     best={x=ship_x+dx,y=ship_y,z=ship_z+dz,amount=amount,distance=distance}
    end
   end
  end
 end
 return best
end

-- The objects of an owner in the player's sector that are of a class, nearest first: {id, lua, digits, distance}.
local function nearby(ctx,owner,sector,class,tried,range)
 local C=ctx.C
 local out={}
 local ok,objects=pcall(ctx.env.GetContainedObjectsByOwner,owner,sector)
 for _,object in ipairs(ok and type(objects)=='table' and objects or {}) do
  local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
  local id=ctx.u64(digits)
  if not tried[digits] and C.IsComponentClass(id,class) then
   local distance=C.GetDistanceBetween(ctx.ship,id)
   if distance>=0 and (not range or distance<=range) then
    out[#out+1]={id=id,lua=object,digits=digits,distance=distance,kind=class}
   end
  end
 end
 table.sort(out,function(first,second)
  return first.distance<second.distance
 end)
 return out
end

-- The next anchor of the fly way: among the nearest asteroids the first whose place yields the ware, else the nearest;
-- without asteroids the player's nearest resource probe of the sector. nil when there is none.
function M.mining_anchor(ctx,ware,tried)
 local sector,sector_id=sector_of(ctx)
 if not sector then
  return nil
 end
 local rocks=nearby(ctx,'ownerless',sector,'asteroid',tried,M.BOT_MINING_ANCHOR_RANGE)
 for i=1,math.min(#rocks,M.BOT_MINING_ANCHOR_LOOK) do
  local position=ctx.C.GetObjectPositionInSector(rocks[i].id)
  local x=tonumber(position.x) or 0
  local y=tonumber(position.y) or 0
  local z=tonumber(position.z) or 0
  local ok,yield=pcall(M.mining_yield,ctx,sector_id,x,y,z)
  if ok and (yield[ware] or 0)>0 then
   return rocks[i]
  end
 end
 if rocks[1] then
  return rocks[1]
 end
 return nearby(ctx,'player',sector,'resourceprobe',tried,nil)[1]
end

-- The player's mining ships other than the own one with room for the ware, nearest first (another sector last).
function M.mining_fleet(ctx,ware)
 local env=ctx.env
 local C=ctx.C
 local own=ctx.plain(ctx.ship)
 local out={}
 local ok,objects=pcall(env.GetContainedObjectsByOwner,'player')
 for _,object in ipairs(ok and type(objects)=='table' and objects or {}) do
  local digits=ctx.plain(env.ConvertIDTo64Bit(object))
  local id=ctx.u64(digits)
  if digits~=own and C.IsComponentClass(id,'ship') then
   local read,purpose=pcall(env.GetComponentData,object,'primarypurpose')
   local fits,capacity=pcall(env.GetWareCapacity,object,ware,true)
   if read and purpose=='mine' and fits and (tonumber(capacity) or 0)>0 then
    local distance=C.GetDistanceBetween(ctx.ship,id)
    out[#out+1]={kind='order',id=id,lua=object,digits=digits,distance=distance>=0 and distance or math.huge}
   end
  end
 end
 table.sort(out,function(first,second)
  return first.distance<second.distance
 end)
 return out
end

-- The ways for this harvest: fly (the own ship has room for the ware) and one order per fleet miner; fly first when the
-- own ship is a miner.
function M.mining_ways(ctx,ware)
 local env=ctx.env
 local ship=ctx.lua_id(ctx.ship)
 local fits,capacity=pcall(env.GetWareCapacity,ship,ware,true)
 local read,purpose=pcall(env.GetComponentData,ship,'primarypurpose')
 local fly=fits and (tonumber(capacity) or 0)>0
 local ways={}
 if fly and read and purpose=='mine' then
  ways[#ways+1]={kind='fly'}
 end
 for _,miner in ipairs(M.mining_fleet(ctx,ware)) do
  ways[#ways+1]=miner
 end
 if fly and not (read and purpose=='mine') then
  ways[#ways+1]={kind='fly'}
 end
 return ways
end

-- The next way: the fly way's anchors and the order's wait start again.
local function next_way(ctx)
 local state=ctx.state
 state.mining_way=state.mining_way+1
 state.mining_still=0
 state.mining_anchor=nil
 state.mining_anchors_used=0
 state.mining_follow=nil
end

-- The fly way: the player's own ship to an anchor, turrets, guns and magnet there.
local function fly(ctx,ware,moved)
 local state=ctx.state
 local C=ctx.C
 local env=ctx.env
 local parts={'mine',ware,'fly'}
 local set=turrets(ctx)
 if set then
  parts[#parts+1]=set
 end
 local anchor=state.mining_anchor
 if anchor and not C.IsComponentClass(anchor.id,anchor.kind) then      -- mined away (or the probe is gone): the next one, no failure
  parts[#parts+1]='anchor_gone='..anchor.digits
  state.mining_tried[anchor.digits]=true
  state.mining_anchor=nil
  anchor=nil
 end
 local dry=anchor and state.mining_anchor_still>=M.BOT_MINING_ANCHOR_READINGS
 local unreached=anchor and state.mining_anchor_flying>=M.BOT_MINING_APPROACH_READINGS
 if dry or unreached then
  parts[#parts+1]='anchor_dry='..anchor.digits
  state.mining_tried[anchor.digits]=true
  state.mining_anchor=nil
  state.mining_anchors_used=state.mining_anchors_used+1
  anchor=nil
 end
 if state.mining_anchors_used>=M.BOT_MINING_ANCHORS then
  magnet(ctx,false)
  ctx.guns(false)
  next_way(ctx)
  parts[#parts+1]='next_way'
  return table.concat(parts,' ')
 end
 if not anchor then
  anchor=M.mining_anchor(ctx,ware,state.mining_tried)
  if not anchor then
   magnet(ctx,false)
   ctx.guns(false)
   next_way(ctx)
   parts[#parts+1]='no_anchor next_way'
   return table.concat(parts,' ')
  end
  state.mining_anchor=anchor
  state.mining_anchor_still=0
  state.mining_anchor_flying=0
  state.mining_follow=nil
  C.SetSofttarget(anchor.id,'')
  parts[#parts+1]='anchor='..anchor.kind..':'..anchor.digits
 end
 local distance=C.GetDistanceBetween(ctx.ship,anchor.id)
 if distance<0 or distance>M.BOT_FIGHT_RANGE then
  ctx.guns(false)
  state.mining_anchor_flying=state.mining_anchor_flying+1
  if not C.IsAutoPilotActive() or state.mining_follow~=anchor.digits then
   state.mining_follow=anchor.digits
   env.StartAutoPilot(anchor.lua)
  end
  parts[#parts+1]='approach '..anchor.digits..' '..math.floor(distance)
  return table.concat(parts,' ')
 end
 state.mining_follow=nil
 state.mining_anchor_flying=0
 if moved then
  state.mining_anchor_still=0
 else
  state.mining_anchor_still=state.mining_anchor_still+1
 end
 parts[#parts+1]='at '..anchor.digits..' '..ctx.close_in(anchor.lua,distance)
 if anchor.kind=='asteroid' then
  ctx.guns(true)                                       -- an own probe is never shot at
  parts[#parts+1]='fire'
 end
 magnet(ctx,true)
 parts[#parts+1]='magnet still='..state.mining_anchor_still
 return table.concat(parts,' ')
end

-- The order way: the interact menu's "Mine" for a fleet miner at the sector's nearest place that yields the ware.
local function order(ctx,ware,miner)
 local state=ctx.state
 local C=ctx.C
 local env=ctx.env
 magnet(ctx,false)
 ctx.guns(false)
 local head='mine '..ware..' order miner='..miner.digits
 if state.mining_ordered[miner.digits] then
  if state.mining_still>=M.BOT_MINING_ORDER_READINGS then
   next_way(ctx)
   return head..' no_progress next_way'
  end
  return head..' wait still='..state.mining_still
 end
 local sector,sector_id=sector_of(ctx)
 if not sector then
  next_way(ctx)
  return head..' no_sector next_way'
 end
 if state.mining_spot==nil then
  state.mining_spot=M.mining_spot(ctx,ware,sector_id)
 end
 local spot=state.mining_spot
 if not spot then
  next_way(ctx)
  return head..' no_spot next_way'
 end
 if not C.IsOrderSelectableFor('MiningPlayer',miner.id) then
  next_way(ctx)
  return head..' not_selectable next_way'
 end
 if not env.GetComponentData(miner.lua,'assignedpilot') then
  next_way(ctx)
  return head..' no_pilot next_way'
 end
 state.mining_ordered[miner.digits]=true
 state.mining_still=0
 env.CreateOrder(miner.lua,'MiningPlayer',{destination={sector,{spot.x,spot.y,spot.z}},ware=ware},false,false,false)
 return head..string.format(' at=%.0f/%.0f/%.0f yield=%d',spot.x,spot.y,spot.z,spot.amount)
end

-- The bot's end (the module's stop(), a STOPPER): a magnet this rule holds is let go there and then; mining_release
-- lets it go only at a later reading, and there is none after the drive window.
M.stopper{name='mining',stop=function(state,tools)
 if state.mining_magnet then
  state.mining_magnet=false
  tools.gate.pilot_stock_inject('state',M.BOT_MINING_KEY_MAGNET,0)
 end
end}

M.rule{name='mining_release',order=6,
 when=function(ctx)
  local state=ctx.state
  if not (ctx.has_ship and state) then
   return false
  end
  if not (state.mining_magnet or state.mining_turrets) then
   return false
  end
  return not (M.mining_harvest(ctx) or M.mining_rock(ctx))
 end,
 act=function(ctx)
  local state=ctx.state
  local parts={'mine release'}
  if magnet(ctx,false) then
   parts[#parts+1]='magnet'
  end
  if state.mining_turrets then
   state.mining_turrets=nil
   ctx.C.SetAllTurretModes(ctx.ship,M.BOT_MINING_MODE_AFTER)
   parts[#parts+1]='turrets='..M.BOT_MINING_MODE_AFTER
  end
  ctx.guns(false)
  return table.concat(parts,' ')
 end}

M.rule{name='mining',order=95,
 when=function(ctx)
  local ware=M.mining_harvest(ctx)
  if ware==nil then
   return false
  end
  ctx.state.mining_ware=ware
  return true
 end,
 act=function(ctx)
  local state=ctx.state
  local ware=state.mining_ware
  local key=ctx.mission.id..':'..ware
  if state.mining_key~=key then
   state.mining_key=key
   state.mining_ways=M.mining_ways(ctx,ware)
   state.mining_way=1
   state.mining_best=ctx.current
   state.mining_still=0
   state.mining_tried={}
   state.mining_ordered={}
   state.mining_spot=nil
   state.mining_anchor=nil
   state.mining_anchors_used=0
   state.mining_follow=nil
  end
  local moved=ctx.current>state.mining_best
  if moved then
   state.mining_best=ctx.current
   state.mining_still=0
  else
   state.mining_still=state.mining_still+1
  end
  if #state.mining_ways==0 then
   ctx.settle()
   magnet(ctx,false)
   return 'mine '..ware..' no_miner'
  end
  if state.mining_way>#state.mining_ways then        -- every way tried: from the first again
   state.mining_way=1
   state.mining_tried={}
   state.mining_ordered={}
   state.mining_spot=nil
  end
  local way=state.mining_ways[state.mining_way]
  if way.kind=='fly' then
   return fly(ctx,ware,moved)
  end
  return order(ctx,ware,way)
 end}

M.rule{name='mining_asteroid',order=350,
 when=function(ctx)
  return M.mining_rock(ctx) and ctx.near
 end,
 act=function(ctx)
  local state=ctx.state
  local parts={'mine asteroid='..ctx.target_id}
  local set=turrets(ctx)
  if set then
   parts[#parts+1]=set
  end
  if state.mining_rock_target~=ctx.target_id then
   state.mining_rock_target=ctx.target_id
   ctx.C.SetSofttarget(ctx.target,'')
  end
  parts[#parts+1]=ctx.close_in(ctx.target_lua,ctx.distance)
  ctx.guns(true)
  magnet(ctx,true)
  parts[#parts+1]='fire magnet'
  return table.concat(parts,' ')
 end}
