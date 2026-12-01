-- The barter (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua): GM_BarterWares 1..3 and
-- the Timelines epilogue's barter at Gantelios's station (story_timelines_epilogue Ch3), the missions of
-- md.GM_BarterWares.UpdateObjectives and md.RML_BarterWares.
--
-- What a person does: brings the wares the station asks for in the ship they fly, docks there and stays in the pilot
-- seat; the mission moves them with trades of its own (0 Cr: a buy offer on the station, a trade order on the ship, the
-- trade computer on docking), then hands the reward over the same way (wares into free cargo of their storage type, or
-- for variants 2 and 3 a ship). Nobody sells the wares at the station's market (that sale would count as the barter's
-- transfer by accident: ConfirmTransfer_Convo_Transfer_Complete matches any trade between the ship and the station).
--
-- Why a rule of its own (live, 23 Nov, run 20261123-170615, GM_BarterWares 1..3 in Sacred Relic): the objective names
-- the station only ("Deliver: 0 / 1501 x Hydrogen", "Deliver: 0 / 14976 x Energy Cells"), the mission has no delivery
-- wares and its type words read nil, so no ware was given; variant 1 stood 'near' at 3.4 km for five minutes, variants
-- 2 and 3 asked the autopilot again and again 6.1 km off the station (the station rule's 6 km never came) and never
-- docked. The epilogue's barter is a plot mission: no hand-in or dock word at all.
--
-- READER barter (order 20, after the objective reader): the mission is a barter when one of its briefing steps (or its
-- objective) reads '<delivered> / <required> x <name>' (only md.GM_BarterWares.UpdateObjectives writes such texts).
--   ctx.barter_steps     {name, delivered, required, ware (nil when no ware has that name: a reward ship), kind
--                        'receive' (the station's resources: the player brings them) or 'give' (its products and trade
--                        wares, or a ship: the reward), transport, volume, held (in the ship's hold)}, one per name
--   ctx.barter_phase     'receive' while a receive count is short, then 'collect' while a give count is, then 'done';
--                        nil: not a barter
--   ctx.barter_station   the barter station's digits (the objective's station; remembered for the steps whose target
--                        is the client actor, IsAwaitingTransfer, or nothing), nil while none was seen
--   ctx.barter_station_lua, ctx.barter_same_sector, ctx.barter_distance (metres, -1 in another sector)
--   ctx.barter_docked    the ship is docked at the barter station; ctx.barter_docked_elsewhere at another one
--   ctx.barter_storage   {transport words, capacity, free} of the ship's cargo storages (nil: not readable)
-- The ware of a name: the station's resources, products and trade wares (GetComponentData allresources, products,
-- tradewares), its trade list, the mission's delivery wares, the hold, and last every economy ware (GetWares), each by
-- GetWareData(ware, 'name'). A name's kind: in the station's resources 'receive', else 'give'; when the station's lists
-- cannot be read, the briefing's first group of steps (one action text) is 'receive'. Its words in the row:
-- barter=<phase>:<ware or name>:<left>.
--
-- RULE barter (order 92): a barter mission with a known station, its target being that station, the client actor or
-- nothing, the station not hostile. Before hold (98: a barter's await step is part of the barter, with its refills),
-- the guidance flight of place (100: a step without a target is still at the station), undock (200: the await step
-- names the client actor, whose ID is not the station's, so undock would leave in the middle of a transfer), approach
-- (300: it stopped 6.1 km off, outside the station rule's range), npc (600: a talk sets player.isinconversation and
-- stops the barter's 5 s checks) and station (700: it would sell the wares at the market). The hunt (90) needs a fight
-- objective. It stands aside while the objective's own target is the station and far (approach answers: the same
-- flight), and for a target that is a ship or another station (another step of the mission).
--   far (the target is the actor or nothing)  the autopilot to the station
--   docked at another station    undock (X4's answer: the docked ship's container is not the barter station)
--   near (M.BOT_DOCK_RANGE), undocked  docking (ctx.start_docking: DockKit, K.dock_fly); the wares only once docked, so
--                                that no transfer starts during the docking flight (a moving ship cancels it, and the
--                                cancel gives the ship a MoveWait order)
--   docked, receive              the owed wares into the hold (cheat BotBarterGive, as much as fits: the hold's free
--                                space of the ware's storage type, MD clamps it again), refilled whenever a transfer
--                                took some; other cargo that fills that storage is unloaded (cheat BotBarterUnload)
--   docked, collect              free space for the reward (the hold's reward and leftovers of that storage type
--                                unloaded, BotBarterUnload, as a person empties the hold between trips), then waiting
--   docked, done or a reward ship  waiting
-- Feedback: docked with the wares in the hold (or space for the reward) and no count moving for M.BOT_BARTER_PATIENCE
-- readings: undock and dock again (the docking event is where the mission makes the trade computer), at most
-- M.BOT_BARTER_REDOCKS times; then 'barter stalled' (the hail and transfer conversation of several ships is not played).
-- No storage of a ware's type at all: 'barter no_storage' (the bot cannot change ships).
--
-- Calls (each a person's call the UI replay captures, or a cheat cue through ctx.cheat = AddUITriggeredEvent, K.GLOBALS):
-- StartAutoPilot, StopAutoPilot (ctx.settle), UndockPlayerShip, K.dock_fly (StartAutoPilot, RequestDockAt), the
-- cheats DockKit (ctx.start_docking), BotBarterGive and BotBarterUnload (tools/dev/native_gate_bot_barter.xml). Reads:
-- GetMissionIDDetails, GetMissionObjectiveStep3, GetComponentData, GetWareData, GetTradeList, GetWares,
-- GetCargoTransportTypes, GetContextByClass, GetDistanceBetween.
-- State: ctx.state.barter (one table per mission: station, names, readings without progress, redocks, gives).
--
-- Multiplayer: the cheats name the ship (event.param3.$ship), not player.ship, so they act on this player's ship in
-- this player's scope. The stock barter keeps one active transfer for every barter (AwaitConfirmTransferWares
-- EnsureOnlyOneInstance) and GetBarteringShips takes player.ship only: two players bartering at once stall each other.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_BARTER_PATIENCE=20     -- readings docked without a count moving before the next way (a transfer: 10-30 s)
M.BOT_BARTER_REDOCKS=2       -- undock-and-dock-again tries before 'stalled'
M.BOT_BARTER_STEPS=24        -- briefing steps read at most
M.BOT_BARTER_WARE_TAGS='economy'   -- the GetWares tags of the last lookup of a name

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'typedef struct { const char* text; const char* actiontext; const char* detailtext; int step; bool failed; bool completedoutofsequence; } MissionObjectiveStep3;',
  'typedef struct { const char* name; const char* transport; uint32_t spaceused; uint32_t capacity; } StorageInfo;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'MissionObjectiveStep3 GetMissionObjectiveStep3(uint64_t missionid, size_t objectiveIndex);',
  'uint32_t GetNumCargoTransportTypes(UniverseID containerid, bool merge);',
  'uint32_t GetCargoTransportTypes(StorageInfo* result, uint32_t resultlen, UniverseID containerid, bool merge, bool aftertradeorders);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'uint32_t GetNumWares(const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);',
  'uint32_t GetWares(const char** result, uint32_t resultlen, const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);'}) do
 pcall(ffi.cdef,line)
end

local function text_of(pointer)
 if type(pointer)=='string' then
  return pointer
 end
 if pointer==nil then
  return ''
 end
 local ok,text=pcall(ffi.string,pointer)
 return ok and text or ''
end

-- '<delivered> / <required> x <name>' anywhere in a text (the objective's text has the action before it:
-- "Deliver: 0 / 1501 x Hydrogen"): delivered, required, name; nil for any other text.
function M.barter_parse(text)
 local delivered,required,name=tostring(text or ''):match('(%d+)%s*/%s*(%d+)%s+x%s+(.-)%s*$')
 if not delivered or name=='' then
  return nil
 end
 return tonumber(delivered),tonumber(required),name
end

-- A Lua list of ware IDs from GetComponentData, or {} (anything else: unreadable).
local function ware_list(ctx,object,field)
 local ok,list=pcall(ctx.env.GetComponentData,object,field)
 if not ok or type(list)~='table' then
  return {},false
 end
 local out={}
 for _,ware in ipairs(list) do
  if type(ware)=='string' then
   out[#out+1]=ware
  end
 end
 return out,true
end

local function ware_name(ctx,ware)
 local ok,name=pcall(ctx.env.GetWareData,ware,'name')
 return ok and name~=nil and tostring(name) or nil
end

-- Every economy ware's name, once per mission (the last lookup of a name no list of the station has).
local function all_wares(ctx,memory)
 if memory.all then
  return memory.all
 end
 memory.all={}
 local C=ctx.C
 local ok,count=pcall(C.GetNumWares,M.BOT_BARTER_WARE_TAGS,false,nil,'')
 count=ok and tonumber(count) or 0
 if count>0 then
  local buffer=ffi.new('const char*[?]',count)
  local ok2,got=pcall(C.GetWares,buffer,count,M.BOT_BARTER_WARE_TAGS,false,nil,'')
  for i=0,(ok2 and tonumber(got) or 0)-1 do
   local ware=text_of(buffer[i])
   local name=ware~='' and ware_name(ctx,ware)
   if name and not memory.all[name] then
    memory.all[name]=ware
   end
  end
 end
 return memory.all
end

-- The station's wares by name: resources (receive) and products and trade wares (give), with whether the lists could
-- be read; the trade list's, the mission's delivery wares' and the hold's names too (kind unknown).
local function station_names(ctx,station_lua,cargo)
 local names={}
 local kinds={}
 local resources,read=ware_list(ctx,station_lua,'allresources')
 for _,ware in ipairs(resources) do
  local name=ware_name(ctx,ware)
  if name then
   names[name]=ware
   kinds[ware]='receive'
  end
 end
 for _,field in ipairs({'products','tradewares'}) do
  local list,ok=ware_list(ctx,station_lua,field)
  read=read or ok
  for _,ware in ipairs(list) do
   local name=ware_name(ctx,ware)
   if name and not names[name] then
    names[name]=ware
    kinds[ware]=kinds[ware] or 'give'
   end
  end
 end
 local others={}
 local ok,trades=pcall(ctx.env.GetTradeList,station_lua)
 for _,offer in ipairs(ok and type(trades)=='table' and trades or {}) do
  others[#others+1]=offer.ware
 end
 for _,wanted in ipairs(ctx.wares or {}) do
  others[#others+1]=wanted.ware
 end
 for ware in pairs(cargo) do
  others[#others+1]=ware
 end
 for _,ware in ipairs(others) do
  local name=type(ware)=='string' and ware_name(ctx,ware)
  if name and not names[name] then
   names[name]=ware
  end
 end
 return names,kinds,read and #resources>0
end

-- The ship's cargo storages: {transport=<words>, capacity, free} (volume), or nil when they cannot be read.
local function storages(ctx)
 local C=ctx.C
 local ok,count=pcall(C.GetNumCargoTransportTypes,ctx.ship,true)
 if not ok then
  return nil
 end
 count=tonumber(count) or 0
 local out={}
 if count<=0 then
  return out
 end
 local buffer=ffi.new('StorageInfo[?]',count)
 local ok2,got=pcall(C.GetCargoTransportTypes,buffer,count,ctx.ship,true,false)
 if not ok2 then
  return nil
 end
 for i=0,(tonumber(got) or 0)-1 do
  local capacity=tonumber(buffer[i].capacity) or 0
  local used=tonumber(buffer[i].spaceused) or 0
  out[#out+1]={transport=text_of(buffer[i].transport)..' '..text_of(buffer[i].name),capacity=capacity,
   free=math.max(0,capacity-used)}
 end
 return out
end

-- The storage of the ship that takes a ware of this transport type, or nil.
function M.barter_storage_for(list,transport)
 for _,storage in ipairs(list or {}) do
  for word in storage.transport:gmatch('%a+') do
   if word==transport then
    return storage
   end
  end
 end
 return nil
end

-- The ship's hold: {ware=amount}.
local function hold(ctx)
 local ok,cargo=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'cargo')
 local out={}
 if ok and type(cargo)=='table' then
  for ware,amount in pairs(cargo) do
   if type(ware)=='string' and tonumber(amount) then
    out[ware]=tonumber(amount)
   end
  end
 end
 return out
end

-- The station's place against the ship's: same sector, distance (metres, -1 in another sector).
local function where(ctx,station)
 if ctx.kind=='object' and ctx.target_id==station then
  return ctx.same_sector and true or false,ctx.distance or -1
 end
 local env=ctx.env
 local ok,own=pcall(env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 local ok2,its=pcall(env.GetComponentData,ctx.lua_id(station),'sectorid')
 if not (ok and ok2) or own==nil or tostring(own)~=tostring(its) then
  return false,-1
 end
 local ok3,distance=pcall(ctx.C.GetDistanceBetween,ctx.ship,ctx.u64(station))
 return true,ok3 and tonumber(distance) or -1
end

-- Docked at the station, docked elsewhere: X4's own answer (the docked ship's container) where it can be read, else
-- the docking flight's.
local function docked(ctx,station)
 if not ctx.is_docked() then
  return false,false
 end
 local ok,container=pcall(ctx.C.GetContextByClass,ctx.ship,'container',false)
 if ok and container~=nil and tonumber(container)~=0 then
  local here=ctx.plain(container)==station
  return here,not here
 end
 local at=ctx.state.docked_at
 if at==nil then
  return false,false
 end
 return at==station,at~=station
end

-- The briefing's steps (the objective's text when it has none): {index, text, actiontext}.
local function briefing(ctx)
 local C=ctx.C
 local count=tonumber(ctx.objective_steps) or 0
 if count<=0 then
  local ok,details=pcall(C.GetMissionIDDetails,ctx.mid)
  count=ok and details~=nil and tonumber(details.numBriefingObjectives) or 0
 end
 local out={}
 for i=1,math.min(count,M.BOT_BARTER_STEPS) do
  local ok,step=pcall(C.GetMissionObjectiveStep3,ctx.mid,i)
  if ok and step~=nil then
   out[#out+1]={index=i,text=text_of(step.text),actiontext=text_of(step.actiontext)}
  end
 end
 local parsed=false
 for _,step in ipairs(out) do
  parsed=parsed or M.barter_parse(step.text)~=nil
 end
 if not parsed and M.barter_parse(ctx.text) then
  out={{index=0,text=ctx.text,actiontext=ctx.objective_type or ''}}
 end
 return out
end

M.reader{name='barter',order=20,read=function(ctx)
 ctx.barter_phase=nil
 ctx.barter_steps={}
 if not ctx.has_ship or not ctx.mission then
  return
 end
 local state=ctx.state
 local memory=state.barter
 if not memory or memory.mission~=ctx.mission.id then
  memory={mission=ctx.mission.id,ware_of={},kind_of={},gave={},still=0,redocks=0,dock_tries=0}
  state.barter=memory
 end
 local parsed={}
 for _,step in ipairs(briefing(ctx)) do
  local delivered,required,name=M.barter_parse(step.text)
  if delivered then
   parsed[#parsed+1]={name=name,delivered=delivered,required=required,actiontext=step.actiontext}
  end
 end
 if #parsed==0 then
  return
 end
 if ctx.kind=='object' and ctx.class=='station' then
  memory.station=ctx.target_id
 end
 local station=memory.station
 ctx.barter_station=station
 local cargo=hold(ctx)
 local names={}
 local kinds={}
 local lists_read=false
 if station then
  ctx.barter_station_lua=ctx.lua_id(station)
  ctx.barter_same_sector,ctx.barter_distance=where(ctx,station)
  ctx.barter_docked,ctx.barter_docked_elsewhere=docked(ctx,station)
  names,kinds,lists_read=station_names(ctx,ctx.barter_station_lua,cargo)
 end
 ctx.barter_storage=storages(ctx)
 local first_action=parsed[1].actiontext
 local seen={}
 for _,step in ipairs(parsed) do
  if not seen[step.name] then
   seen[step.name]=true
   local ware=memory.ware_of[step.name] or names[step.name]
   if not ware then
    ware=all_wares(ctx,memory)[step.name]
   end
   if ware then
    memory.ware_of[step.name]=ware
   end
   local kind
   if ware and kinds[ware] then
    kind=kinds[ware]
   elseif ware and lists_read then
    kind='give'
   else
    kind=(step.actiontext==first_action) and 'receive' or 'give'
   end
   if not ware then
    kind='give'           -- no ware has that name: a reward ship (variants 2 and 3)
   end
   local transport
   local volume
   if ware then
    local ok,transport_text=pcall(ctx.env.GetWareData,ware,'transport')
    transport=ok and transport_text and tostring(transport_text) or nil
    local ok2,volume_value=pcall(ctx.env.GetWareData,ware,'volume')
    volume=ok2 and tonumber(volume_value) or 1
    if volume<=0 then
     volume=1
    end
   end
   ctx.barter_steps[#ctx.barter_steps+1]={name=step.name,delivered=step.delivered,required=step.required,ware=ware,
    kind=kind,transport=transport,volume=volume,held=ware and cargo[ware] or 0}
  end
 end
 ctx.barter_cargo=cargo
 local phase='done'
 local shown
 for _,kind in ipairs({'receive','give'}) do
  for _,step in ipairs(ctx.barter_steps) do
   if phase=='done' and step.kind==kind and step.delivered<step.required then
    phase=kind=='receive' and 'receive' or 'collect'
    shown=step
   end
  end
 end
 ctx.barter_phase=phase
 -- the barter's wares come by its own cheat once docked (BotBarterGive, as much as fits): the module's gift of the
 -- wares the mission wants would load them for the docking flight, where a transfer that starts is cancelled by the
 -- moving ship (and its MoveWait order)
 ctx.give_skip=true
 ctx.row_extra[#ctx.row_extra+1]='barter='..phase..(shown and ':'..ctx.word(shown.ware or shown.name)..':'..
  (shown.required-shown.delivered) or '')
end}

-- The rule's helpers.

-- The counts so far (every step's delivered summed): what moves when a transfer went through.
local function counted(ctx)
 local sum=0
 for _,step in ipairs(ctx.barter_steps) do
  sum=sum+step.delivered
 end
 return sum
end

-- Free units of a ware in the ship's storage of its type (minus what this reading has given already): units, storage;
-- units nil when the storages cannot be read (MD clamps), 0 with no storage of that type.
local function fits(ctx,step,used)
 if not ctx.barter_storage then
  return nil,nil
 end
 local storage=step.transport and M.barter_storage_for(ctx.barter_storage,step.transport)
 if not storage then
  return 0,nil
 end
 return math.max(0,math.floor((storage.free-(used[storage] or 0))/step.volume)),storage
end

-- The cargo that fills a storage, but no ware the station still wants: unloaded (BotBarterUnload), as a person empties
-- the hold elsewhere. Returns the action words, or nil when there is nothing to unload.
local function unload(ctx,storage,for_name)
 local owed={}
 for _,step in ipairs(ctx.barter_steps) do
  if step.ware and step.kind=='receive' and step.delivered<step.required then
   owed[step.ware]=true
  end
 end
 local parts={}
 local wares={}
 for ware in pairs(ctx.barter_cargo) do
  wares[#wares+1]=ware
 end
 table.sort(wares)
 for _,ware in ipairs(wares) do
  local amount=ctx.barter_cargo[ware]
  local ok,transport=pcall(ctx.env.GetWareData,ware,'transport')
  if amount>0 and not owed[ware] and ok and transport and
   M.barter_storage_for({storage},tostring(transport))~=nil then
   ctx.cheat('BotBarterUnload',{ship=ctx.lua_id(ctx.ship),ware=ware,amount=amount})
   parts[#parts+1]='unload '..ware..'='..amount
  end
 end
 if #parts==0 then
  return nil
 end
 return table.concat(parts,' ')..' for='..ctx.word(for_name)
end

-- Docked at the barter station, receive phase: the owed wares into the hold (refilled when a transfer took some).
local function feed(ctx,memory)
 local parts={}
 local used={}
 local waiting
 for _,step in ipairs(ctx.barter_steps) do
  if step.kind=='receive' and step.ware and step.delivered<step.required then
   local owed=step.required-step.delivered
   local want=owed-step.held
   local free,storage=fits(ctx,step,used)
   local key=step.delivered..'/'..step.held
   if want>0 and memory.gave[step.ware]~=key then
    if free==0 and storage==nil then
     parts[#parts+1]='no_storage '..step.ware..' transport='..tostring(step.transport)
    elseif free==0 then
     local emptied=unload(ctx,storage,step.ware)
     if emptied then
      parts[#parts+1]=emptied
     elseif step.held==0 then
      parts[#parts+1]='hold_full '..step.ware
     end
    else
     local amount=free and math.min(want,free) or want
     memory.gave[step.ware]=key
     if storage then
      used[storage]=(used[storage] or 0)+amount*step.volume
     end
     ctx.cheat('BotBarterGive',{ship=ctx.lua_id(ctx.ship),ware=step.ware,amount=amount})
     parts[#parts+1]='give '..step.ware..'='..amount..' owed='..owed..' held='..step.held
    end
   end
   waiting=waiting or step
  end
 end
 if #parts>0 then
  return table.concat(parts,' ')
 end
 if waiting then
  return 'wait receive '..waiting.ware..' '..waiting.delivered..'/'..waiting.required..' held='..waiting.held..
   ' still='..memory.still
 end
 return nil
end

-- Docked at the barter station, collect phase: space for the reward (the hold's other cargo of its type unloaded).
local function collect(ctx,memory)
 for _,step in ipairs(ctx.barter_steps) do
  if step.kind=='give' and step.delivered<step.required then
   if not step.ware then
    return 'wait collect '..ctx.word(step.name)..' '..step.delivered..'/'..step.required
   end
   local free,storage=fits(ctx,step,{})
   if free==0 and storage==nil then
    return 'no_storage '..step.ware..' transport='..tostring(step.transport)
   end
   local key='collect/'..step.delivered..'/'..step.held
   if free==0 and memory.gave[step.ware]~=key then
    memory.gave[step.ware]=key
    local emptied=unload(ctx,storage,step.ware)
    if emptied then
     return emptied
    end
   end
   return 'wait collect '..step.ware..' '..step.delivered..'/'..step.required..' free='..tostring(free)..
    ' still='..memory.still
  end
 end
 return nil
end

-- Whether there is something for a transfer to move: owed wares in the hold, or a reward to collect.
local function movable(ctx)
 if ctx.barter_phase=='collect' then
  return true
 end
 for _,step in ipairs(ctx.barter_steps) do
  if step.kind=='receive' and step.delivered<step.required and step.held>0 then
   return true
  end
 end
 return false
end

-- Whether the next way is due: docked, something to move (wares held, or a reward to collect), and no count moved for
-- M.BOT_BARTER_PATIENCE readings.
local function stalled(ctx,memory)
 local sum=counted(ctx)
 if memory.counted~=sum then
  memory.counted=sum
  memory.still=0
  memory.redocks=0
  return false
 end
 if not movable(ctx) then
  memory.still=0
  return false
 end
 memory.still=memory.still+1
 return memory.still>=M.BOT_BARTER_PATIENCE
end

M.rule{name='barter',order=92,
 when=function(ctx)
  if not ctx.barter_phase or not ctx.barter_station or ctx.fight then
   return false
  end
  if ctx.kind=='object' and ctx.class~='station' and ctx.class~='npc' then
   return false                        -- a ship or anything else: another step of the mission
  end
  if ctx.kind=='object' and ctx.class=='station' and ctx.target_id~=ctx.barter_station then
   return false                        -- another station
  end
  if ctx.barter_docked or ctx.barter_docked_elsewhere then
   return true
  end
  local near=ctx.barter_same_sector and ctx.barter_distance>=0 and ctx.barter_distance<M.BOT_DOCK_RANGE
  if near then
   return true
  end
  return not (ctx.kind=='object' and ctx.target_id==ctx.barter_station)   -- far from its own target: approach answers
 end,
 act=function(ctx)
  local state=ctx.state
  local memory=state.barter
  local station=ctx.barter_station
  ctx.guns(false)
  if ctx.barter_docked_elsewhere then
   state.docked_at=nil
   local answer=X4LAN_MISSION_BOT.undock(ctx)
   return 'barter undock elsewhere '..(answer~=nil and text_of(answer) or 'nil')
  end
  if not ctx.barter_docked then
   local near=ctx.barter_same_sector and ctx.barter_distance>=0 and ctx.barter_distance<M.BOT_DOCK_RANGE
   if not near then
    if ctx.C.IsAutoPilotActive() and memory.flying==station then
     return 'barter flying station='..station
    end
    memory.flying=station
    ctx.env.StartAutoPilot(ctx.barter_station_lua)
    return 'barter fly station='..station
   end
   memory.flying=nil
   ctx.settle()
   memory.dock_tries=memory.dock_tries+1
   return 'barter '..ctx.start_docking(station)..' try='..memory.dock_tries
  end
  state.docked_at=station
  if ctx.C.IsAutoPilotActive() then
   ctx.env.StopAutoPilot()
  end
  if stalled(ctx,memory) then
   if memory.redocks<M.BOT_BARTER_REDOCKS then
    memory.redocks=memory.redocks+1
    memory.still=0
    memory.gave={}
    state.docked_at=nil
    local answer=X4LAN_MISSION_BOT.undock(ctx)
    return 'barter redock try='..memory.redocks..' undock '..(answer~=nil and text_of(answer) or 'nil')
   end
   memory.still=M.BOT_BARTER_PATIENCE
   return 'barter stalled '..ctx.barter_phase..' redocks='..memory.redocks
  end
  local action
  if ctx.barter_phase=='receive' then
   action=feed(ctx,memory)
  elseif ctx.barter_phase=='collect' then
   action=collect(ctx,memory)
  end
  return 'barter '..(action or 'wait '..ctx.barter_phase)
 end}
