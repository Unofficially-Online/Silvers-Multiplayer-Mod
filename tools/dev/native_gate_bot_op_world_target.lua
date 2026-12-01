-- The world target fixture (a plan op of the mission bot's op registry, X4LAN_MISSION_BOT.op in
-- tools/dev/native_gate_mission_bot.lua; its MD cues in tools/dev/native_gate_bot_op_world_target.xml).
--
-- Some missions only exist when the world holds a target in the right condition: GM_RepairObject and the guilds'
-- Maintain_Satellites need a satellite of the offering station's owner below 80 % hull in its cluster;
-- GM_RepairSignalLeaks needs data leaks already placed on a station near the player (the leak manager stops placing
-- them once gm_force has switched the generic mission manager off); long fights (mines, towers, stations of the
-- Station_Offensive missions) end sooner on a weakened hull. In a fresh world none of this is there, so the sweep puts it
-- there. These change the world, not the player, and are outside the allowed cheats: a run that uses them is assisted.
--
-- CANONICAL: the op is in every client's plan at the same tick and is the probe's own call there. It changes the world
-- only through MD (AddUITriggeredEvent to a cue of its own MD file, so the same cue runs at the same tick on every
-- client), and it decides only from its arguments and from the slots' ships and saved IDs, which are the same on every
-- client; it reads nothing of a client's own UI.
--
-- The plan entries ({tick, 'world_target', WHAT, ...}):
--   {tick,'world_target','satellite',SLOT[,PERCENT[,STATIONS]]}
--       a new satellite of the station's owner 2 to 4 km from each of the STATIONS (default 1) stations nearest slot
--       SLOT's ship by gate distance, chosen as gm_force's MD GmForce chooses its offer stations, with PERCENT hull
--       (default 50; GM_RepairObject takes a satellite below 80 %). Rows WORLD_TARGET_SATELLITE.
--   {tick,'world_target','leaks',SLOT[,COUNT]}
--       COUNT (default 2) data leaks on the station nearest slot SLOT's ship in its sector (no player, Xenon, Kha'ak or
--       ownerless station), on the station's own leak slots, tracked by the stock leak manager as its own leaks are,
--       so GM_RepairSignalLeaks counts them. Rows WORLD_TARGET_LEAKS.
--   {tick,'world_target','module',SLOT[,PERCENT[,COUNT]]}
--       the first COUNT (default 1) modules of the station nearest slot SLOT's ship in its sector (no player or
--       ownerless station) at PERCENT hull (default 50). Rows WORLD_TARGET_MODULE.
--   {tick,'world_target','hull',TARGET,PERCENT}
--       any object's hull: TARGET is a slot (its ship), a saved ID, or 'id:<decimal runtime ID>' (an object the run
--       made, a mission's target); a station gets the hull on every module. Rows WORLD_TARGET_HULL.
-- The call answers 'lua <what> ...' when the event was raised, or 'refused <why>' (nothing raised).
local M=X4LAN_MISSION_BOT

local WorldTarget={}
X4LAN_BOT_WORLD_TARGET=WorldTarget

WorldTarget.SCREEN='X4LAN_BotWorldTarget'
WorldTarget.DEFAULT_PERCENT=50          -- hull percent of a damaged target
WorldTarget.STOCK_DAMAGED_BELOW=80      -- gm_repairobject.xml RepairObject_SetupSatellites keeps hullpercentage lt 80
WorldTarget.DEFAULT_STATIONS=1
WorldTarget.MAX_STATIONS=8              -- GmForce asks the 8 nearest stations, no more
WorldTarget.DEFAULT_LEAKS=2
WorldTarget.MAX_LEAKS=8                 -- signal_leaks.xml CalculateLeakCounts: at most 8 leaks on a station
WorldTarget.DEFAULT_MODULES=1
WorldTarget.MAX_MODULES=64
WorldTarget.MIN_PERCENT=1               -- 0 would destroy the target
WorldTarget.MAX_PERCENT=100

-- A whole number from a plan argument between low and high, the default when it is absent; nil and why when it is not.
function WorldTarget.whole(value,default,low,high,name)
 if value==nil then
  return default
 end
 local number=tonumber(value)
 if number==nil or number~=math.floor(number) then
  return nil,name..'_not_whole'
 end
 if number<low or number>high then
  return nil,name..'_out_of_range'
 end
 return number
end

-- The Lua ID of a slot's ship, or nil and why.
function WorldTarget.slot_ship(tools,slot)
 if type(slot)~='number' then
  return nil,'slot_not_a_number'
 end
 local ok,ship=pcall(tools.slot_lua,slot)
 if not ok or ship==nil then
  return nil,'no_ship_of_slot_'..tostring(slot)
 end
 return ship
end

-- The Lua ID of a hull target: a slot number (its ship), 'id:<decimal runtime ID>' or a saved ID; or nil and why.
function WorldTarget.target_lua(tools,target)
 if type(target)=='number' then
  return WorldTarget.slot_ship(tools,target)
 end
 if type(target)~='string' or target=='' then
  return nil,'no_target'
 end
 local runtime=target:match('^id:(%d+)$')
 if runtime then
  return tools.env.ConvertStringToLuaID(runtime)
 end
 if target:sub(1,3)=='id:' then
  return nil,'bad_runtime_id'
 end
 local ok,lua=pcall(tools.saved_lua,target)
 if not ok or lua==nil then
  return nil,'saved_id_unresolved'
 end
 return lua
end

-- {tick,'world_target','satellite',SLOT,PERCENT,STATIONS}
local function satellite_event(tools,entry)
 local ship,why=WorldTarget.slot_ship(tools,entry[4] or 1)
 if not ship then
  return nil,why
 end
 local percent,bad_percent=WorldTarget.whole(entry[5],WorldTarget.DEFAULT_PERCENT,WorldTarget.MIN_PERCENT,
  WorldTarget.MAX_PERCENT,'percent')
 if not percent then
  return nil,bad_percent
 end
 local stations,bad_stations=WorldTarget.whole(entry[6],WorldTarget.DEFAULT_STATIONS,1,WorldTarget.MAX_STATIONS,'stations')
 if not stations then
  return nil,bad_stations
 end
 local param={ship=ship,percent=percent,stations=stations}
 local text='slot='..tostring(entry[4] or 1)..' percent='..percent..' stations='..stations
 if percent>=WorldTarget.STOCK_DAMAGED_BELOW then
  text=text..' not_damaged_for_repair_missions'
 end
 return 'Satellite',param,text
end

-- {tick,'world_target','leaks',SLOT,COUNT}
local function leaks_event(tools,entry)
 local ship,why=WorldTarget.slot_ship(tools,entry[4] or 1)
 if not ship then
  return nil,why
 end
 local count,bad_count=WorldTarget.whole(entry[5],WorldTarget.DEFAULT_LEAKS,1,WorldTarget.MAX_LEAKS,'count')
 if not count then
  return nil,bad_count
 end
 return 'Leaks',{ship=ship,count=count},'slot='..tostring(entry[4] or 1)..' count='..count
end

-- {tick,'world_target','module',SLOT,PERCENT,COUNT}
local function module_event(tools,entry)
 local ship,why=WorldTarget.slot_ship(tools,entry[4] or 1)
 if not ship then
  return nil,why
 end
 local percent,bad_percent=WorldTarget.whole(entry[5],WorldTarget.DEFAULT_PERCENT,WorldTarget.MIN_PERCENT,
  WorldTarget.MAX_PERCENT,'percent')
 if not percent then
  return nil,bad_percent
 end
 local count,bad_count=WorldTarget.whole(entry[6],WorldTarget.DEFAULT_MODULES,1,WorldTarget.MAX_MODULES,'count')
 if not count then
  return nil,bad_count
 end
 local text='slot='..tostring(entry[4] or 1)..' percent='..percent..' count='..count
 return 'Module',{ship=ship,percent=percent,count=count},text
end

-- {tick,'world_target','hull',TARGET,PERCENT}
local function hull_event(tools,entry)
 local target,why=WorldTarget.target_lua(tools,entry[4])
 if not target then
  return nil,why
 end
 if entry[5]==nil then
  return nil,'no_percent'
 end
 local percent,bad_percent=WorldTarget.whole(entry[5],nil,WorldTarget.MIN_PERCENT,WorldTarget.MAX_PERCENT,'percent')
 if not percent then
  return nil,bad_percent
 end
 return 'Hull',{target=target,percent=percent},'target='..tostring(entry[4])..' percent='..percent
end

WorldTarget.KINDS={satellite=satellite_event,leaks=leaks_event,module=module_event,hull=hull_event}

-- The MD event of a plan entry: control, param, text; or nil and why. Decided from the entry and the slots' ships only.
function WorldTarget.event(tools,entry)
 local kind=entry[3]
 local make=WorldTarget.KINDS[kind]
 if not make then
  return nil,'unknown_kind_'..tostring(kind)
 end
 return make(tools,entry)
end

function WorldTarget.call(entry,tools)
 local control,param,text=WorldTarget.event(tools,entry)
 if not control then
  return 'refused '..tostring(entry[3])..' '..tostring(param)
 end
 tools.env.AddUITriggeredEvent(WorldTarget.SCREEN,control,param)
 return 'lua '..tostring(entry[3])..' '..text
end

M.op{name='world_target',canonical=true,call=WorldTarget.call}
