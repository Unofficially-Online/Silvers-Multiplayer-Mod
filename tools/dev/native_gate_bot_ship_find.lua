-- The cargo ship's reads (rule ship, tools/dev/native_gate_bot_ship.lua): what storage the mission needs and whether
-- the player's ship has it, which shipyard or wharf builds a ship that has it (and that a person may buy there: the
-- ship configuration's licence check), what the ship and its loadout cost, the build task of the ship once it is
-- ordered, the transporter targets on that ship and the seat in its cockpit. Read only: everything here only asks X4
-- (the stock menus' own reads: the trade menu's storage list, the ship configuration's builder macros, licences and
-- prices, the transporter menu's targets, the target monitor's control positions, the interact menu's actions); the
-- rule makes the calls that change the world.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

-- Mission type words of a mission that is about carrying wares or people.
M.BOT_SHIP_WORDS={deliver=true,restock=true,trade=true,transport=true,supply=true}
-- The objective types (the objective reader's ctx.objective_type) of a step that brings people aboard. Only these make
-- a people need: missiontype.transport is also the type of item pickups (the guild's Retrieve_Dead_Drop, the pirates'
-- RetrieveItem: objective 'pickup') and of crew hires (GM_GetExactCrew: 'acquire_crew', the crew rule's).
M.BOT_SHIP_PEOPLE_OBJECTIVES={pickup_person=true}
-- A passenger mission has its pickup and its flight (GM_Transport_Passengers: 2 briefing steps). A pickup_person
-- mission with more steps has a job on the way that wants another ship (GMC_Assisted_Task and the guilds'
-- Assisted_Task: find and collect with a solid mining ship, the passenger menu's whitelist): the mining rule's.
M.BOT_SHIP_PASSENGER_STEPS=3
-- The storage transport tags a ware can need (GetWareData transport) and a ship's storage can have.
M.BOT_SHIP_TAGS={container=true,solid=true,liquid=true}
-- Ship classes in the order the bot prefers them: an M freighter docks at every pad and has a transporter.
M.BOT_SHIP_CLASS_RANK={ship_m=1,ship_l=2,ship_s=3,ship_xl=4}
-- People are carried in S and M ships only (the passenger's "Choose Ship" lists docked S and M ships).
M.BOT_SHIP_PEOPLE_CLASSES={ship_s=true,ship_m=true}
M.BOT_SHIP_VOLUME_SPARE=1.25      -- the hold wanted: a quarter more than the wares' volume
M.BOT_SHIP_UNKNOWN_VOLUME=1       -- m3 per unit when X4 names no volume for a ware
-- The ware lists whose wares a rule carries trip by trip (the trade rule's ctx.trade_wares, native_gate_bot_trade.lua):
-- the player's own hold may take M.BOT_SHIP_TRADE_TRIPS loads of them before a bigger ship is wanted. Every other list
-- (the module's gift, readers' lists) must fit at once. Live 24 Nov (run 20261124-013922, GM_LargeSupply): 558 m3 of
-- medical supplies and soja husk against a hold of 540 m3 sent the bot to buy a freighter at a wharf in another
-- cluster, and the ten minutes went by on the way there; two trips of the trade rule carry it.
M.BOT_SHIP_TRIP_LISTS={trade_wares=true}
M.BOT_SHIP_TRADE_TRIPS=3
M.BOT_SHIP_SEAT_CONNECTIONS=40    -- connections ConnectionNN asked for a control position
-- Connection names asked for a control position before the ConnectionNN ones. X4's own names of a cockpit's seats are
-- not known from the stock Lua (the target monitor gets them from the crosshair's message); a live run should name them.
M.BOT_SHIP_SEAT_NAMES={'con_controlposition','con_controlposition_01','con_pilot','con_pilot_01','con_seat',
 'con_seat_01','controlposition','pilot'}
-- Words of the seat's action type (U::ControlPositionAction, presentation/ui/menus/ui_compslot.h), lower case: on a control
-- position with several actions, the one whose type holds one of these is taken.
M.BOT_SHIP_SEAT_WORDS={'controlposition','control','seat','sit','pilot','command'}
-- The loadout's parts the price adds up (UILoadout2 as the build op's loadout fills it): per part list its field, and
-- what one entry counts (its macro once, `count` or `amount` of it, or its software ware).
M.BOT_SHIP_LOADOUT_PARTS={
 {list='weapons'},{list='turrets'},{list='shields'},{list='engines'},
 {list='turretgroups',count='count'},{list='shieldgroups',count='count'},
 {list='ammo',count='amount'},{list='units',count='amount'},
 {list='software',ware=true},
}

-- The exports read here and the types they take, declared once when first needed (a type a stock menu has declared
-- already is left as it is).
local SHIP_TYPES={
 {'UniverseID','typedef uint64_t UniverseID;'},
 {'BuildTaskID','typedef uint64_t BuildTaskID;'},
 {'UIComponentSlot','typedef struct { UniverseID component; const char* connection; } UIComponentSlot;'},
 {'StorageInfo','typedef struct { const char* name; const char* transport; uint32_t spaceused; uint32_t capacity; } StorageInfo;'},
 {'UIAction','typedef struct { uint32_t id; const char* text; const char* type; bool ispossible; bool istobedisplayed; } UIAction;'},
 {'BuildTaskInfo','typedef struct { BuildTaskID id; UniverseID buildingcontainer; UniverseID component; const char* macro; '..
   'const char* factionid; UniverseID buildercomponent; int64_t price; bool ismissingresources; uint32_t queueposition; } BuildTaskInfo;'},
}
local SHIP_FUNCTIONS={
 'uint32_t GetNumCargoTransportTypes(UniverseID containerid, bool merge);',
 'uint32_t GetCargoTransportTypes(StorageInfo* result, uint32_t resultlen, UniverseID containerid, bool merge, bool aftertradeorders);',
 'uint32_t GetPeopleCapacity(UniverseID controllableid, const char* macroname, bool includepilot);',
 'uint32_t GetNumContainerBuilderMacros(UniverseID containerid);',
 'uint32_t GetContainerBuilderMacros(const char** result, uint32_t resultlen, UniverseID containerid);',
 'const char* GetMacroClass(const char* macroname);',
 'int64_t GetBuildWarePrice(UniverseID containerid, const char* warename);',
 'uint32_t GetNumBuildTasks(UniverseID containerid, UniverseID buildmoduleid, bool isinprogress, bool includeupgrade);',
 'uint32_t GetBuildTasks(BuildTaskInfo* result, uint32_t resultlen, UniverseID containerid, UniverseID buildmoduleid, bool isinprogress, bool includeupgrade);',
 'uint32_t GetNumAllFactionShips(const char* factionid);',
 'uint32_t GetAllFactionShips(UniverseID* result, uint32_t resultlen, const char* factionid);',
 'UniverseID GetPlayerContainerID(void);',
 'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
 'uint32_t GetNumValidTransporterTargets2(UniverseID componentid, UIComponentSlot currentlocation);',
 'uint32_t GetValidTransporterTargets2(UIComponentSlot* result, uint32_t resultlen, UniverseID componentid, UIComponentSlot currentlocation);',
 'UniverseID GetRoomForTransporter(UIComponentSlot transporter);',
 'uint32_t GetNumCompSlotPlayerActions(UIComponentSlot compslot);',
 'uint32_t GetCompSlotPlayerActions(UIAction* result, uint32_t resultlen, UIComponentSlot compslot);',
 'const char* GetCompSlotControlPosition(UniverseID componentid, const char* connectionname);',
 'bool HasResearched(const char* wareid);',
 -- the calls the rule makes (each a person's click, captured: see the rule's file)
 'bool GetUp(void);',
 'void TransportPlayerToTarget(UIComponentSlot target);',
 'bool PerformCompSlotPlayerAction(UIComponentSlot compslot, uint32_t actionid);',
}
function M.ship_declare()
 if M.ship_declared then
  return
 end
 M.ship_declared=true
 for _,entry in ipairs(SHIP_TYPES) do
  local known=pcall(ffi.typeof,entry[1])
  if not known then
   pcall(ffi.cdef,entry[2])
  end
 end
 for _,line in ipairs(SHIP_FUNCTIONS) do
  pcall(ffi.cdef,line)
 end
end

-- An ID's digits, for comparing IDs of any form (cdata, Lua ID, text).
local function digits_of(ctx,id)
 if id==nil then
  return '0'
 end
 if type(id)~='cdata' and type(id)~='number' and type(id)~='string' then
  local ok,converted=pcall(ctx.env.ConvertIDTo64Bit,id)
  if ok and converted~=nil then
   id=converted
  end
 end
 return ctx.plain(id)
end
M.ship_digits=digits_of

-- ---------------------------------------------------------------------------------------------------------------------
-- What the mission needs.

-- Every ware list the bot knows for the mission: ctx.wares and the lists readers add as ctx.<reader>_wares (the same
-- {ware, amount, inventory} entries), each ware once (the first list that names it counts). The second answer: the
-- wares that only a list of M.BOT_SHIP_TRIP_LISTS named, as a set ({ware=true}).
function M.ship_wares(ctx)
 local out={}
 local seen={}
 local by_trips={}
 local function add(list,trips)
  for _,entry in ipairs(type(list)=='table' and list or {}) do
   if type(entry)=='table' and type(entry.ware)=='string' and not seen[entry.ware] then
    seen[entry.ware]=true
    out[#out+1]=entry
    if trips then
     by_trips[entry.ware]=true
    end
   end
  end
 end
 add(ctx.wares,false)
 local names={}
 for key,value in pairs(ctx) do
  if type(key)=='string' and key~='wares' and key:match('_wares$') and type(value)=='table' then
   names[#names+1]=key
  end
 end
 table.sort(names)
 for _,key in ipairs(names) do
  add(ctx[key],M.BOT_SHIP_TRIP_LISTS[key]==true)
 end
 return out,by_trips
end

-- The ship's storage by transport tag: {container=<m3>, solid=<m3>, ...}, or nil when X4's list cannot be read.
-- A storage of several tags (universal storage) counts for each of them.
function M.ship_storage(ctx,ship)
 M.ship_declare()
 local C=ctx.C
 local ok,count=pcall(function()
  return tonumber(C.GetNumCargoTransportTypes(ship,true))
 end)
 if not ok or count==nil then
  return nil
 end
 local storage={}
 if count==0 then
  return storage
 end
 local buffer=ffi.new('StorageInfo[?]',count)
 local read,filled=pcall(function()
  return tonumber(C.GetCargoTransportTypes(buffer,count,ship,true,false))
 end)
 if not read or filled==nil then
  return nil
 end
 for i=0,filled-1 do
  local transport=buffer[i].transport~=nil and ffi.string(buffer[i].transport) or ''
  local capacity=tonumber(buffer[i].capacity) or 0
  for tag in transport:gmatch('%a+') do
   storage[tag]=(storage[tag] or 0)+capacity
  end
 end
 return storage
end

-- The volume (m3) the mission's wares need per transport tag: {container=<m3>, ...}; inventory items need none.
function M.ship_ware_volumes(ctx,wares)
 local volumes={}
 local any=false
 for _,entry in ipairs(wares) do
  if not entry.inventory then
   local ok,transport=pcall(ctx.env.GetWareData,entry.ware,'transport')
   if ok and M.BOT_SHIP_TAGS[transport] then
    local read,volume=pcall(ctx.env.GetWareData,entry.ware,'volume')
    volume=read and tonumber(volume) or M.BOT_SHIP_UNKNOWN_VOLUME
    local amount=(tonumber(entry.amount) or 0)+M.BOT_GIVE_SPARE
    if amount<=M.BOT_GIVE_SPARE then
     amount=M.BOT_GIVE_DEFAULT+M.BOT_GIVE_SPARE
    end
    volumes[transport]=(volumes[transport] or 0)+amount*volume
    any=true
   end
  end
 end
 return any and volumes or nil
end

-- The people the mission carries: what its objective still counts, at least one.
function M.ship_people_wanted(ctx)
 local left=(tonumber(ctx.maximum) or 0)-(tonumber(ctx.current) or 0)
 return math.max(1,left)
end

-- Whether the mission's step brings passengers aboard: a pickup_person objective of a passenger mission (at most
-- M.BOT_SHIP_PASSENGER_STEPS briefing steps), and no crew to hire (a reader's ctx.crew_request is the crew rule's).
function M.ship_people_step(ctx)
 if not M.BOT_SHIP_PEOPLE_OBJECTIVES[ctx.objective_type or ''] then
  return false
 end
 if ctx.crew_request then
  return false
 end
 local steps=tonumber(ctx.objective_steps) or 0
 return steps<=M.BOT_SHIP_PASSENGER_STEPS
end

-- The volumes (m3 per transport tag) of the wares that must fit the hold at once, and of those a rule carries trip by
-- trip (M.BOT_SHIP_TRIP_LISTS); each {} when there are none.
local function split_volumes(ctx)
 local wares,by_trips=M.ship_wares(ctx)
 local at_once={}
 local in_trips={}
 for _,entry in ipairs(wares) do
  if by_trips[entry.ware] then
   in_trips[#in_trips+1]=entry
  else
   at_once[#at_once+1]=entry
  end
 end
 return M.ship_ware_volumes(ctx,at_once) or {},M.ship_ware_volumes(ctx,in_trips) or {}
end

-- The storage the wares need that the ship's hold lacks, written into need (tags, volumes, parts): a tag is short
-- when the hold does not take the wares wanted at once, or not all of them in M.BOT_SHIP_TRADE_TRIPS loads. True when
-- one is short, false when none is, nil when the ship's storage cannot be read.
local function storage_gap(ctx,need)
 local at_once,in_trips=split_volumes(ctx)
 local tags={}
 for tag in pairs(at_once) do
  tags[tag]=true
 end
 for tag in pairs(in_trips) do
  tags[tag]=true
 end
 if next(tags)==nil then
  return false
 end
 local storage=M.ship_storage(ctx,ctx.ship)
 if not storage then
  return nil
 end
 local short=false
 for tag in pairs(tags) do
  local hold=storage[tag] or 0
  local once=at_once[tag] or 0
  local volume=once+(in_trips[tag] or 0)
  if hold<once or hold*M.BOT_SHIP_TRADE_TRIPS<volume then
   short=true
   need.tags[tag]=true
   need.volumes[tag]=math.ceil(volume*M.BOT_SHIP_VOLUME_SPARE)
   need.parts[#need.parts+1]=tag..'='..math.ceil(volume)..'/'..math.floor(hold)
  end
 end
 return short
end

-- What the mission needs that the player's ship does not have, or nil (nothing, or nothing that can be read):
--   {tags={container=true,...}, volumes={container=<m3>,...}, people=<n> or nil, words='container=800 ...'}
function M.ship_need(ctx)
 if not (ctx.has_ship and ctx.any(ctx.words,M.BOT_SHIP_WORDS)) then
  return nil
 end
 local need={tags={},volumes={},parts={}}
 local missing=storage_gap(ctx,need)
 if missing==nil then
  return nil
 end
 if M.ship_people_step(ctx) then
  local ok,capacity=pcall(function()
   M.ship_declare()
   return tonumber(ctx.C.GetPeopleCapacity(ctx.ship,'',false))
  end)
  local wanted=M.ship_people_wanted(ctx)
  if ok and capacity~=nil and capacity<wanted then
   missing=true
   need.people=wanted
   need.parts[#need.parts+1]='people='..wanted..'/'..capacity
  end
 end
 if not missing then
  return nil
 end
 table.sort(need.parts)
 need.words=table.concat(need.parts,' ')
 return need
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Which ship and where.

-- What a ship macro offers: {macro, class, rank, tags, capacity (m3, nil unknown), people, purpose, price}.
function M.ship_macro_info(ctx,station,macro)
 local env=ctx.env
 local info={macro=macro,tags={}}
 local ok,class=pcall(function()
  return ffi.string(ctx.C.GetMacroClass(macro))
 end)
 info.class=ok and class or '?'
 info.rank=M.BOT_SHIP_CLASS_RANK[info.class] or 9
 local read,purpose,tags=pcall(env.GetMacroData,macro,'primarypurpose','storagetags')
 if read then
  info.purpose=purpose
  for tag,on in pairs(type(tags)=='table' and tags or {}) do
   if on then
    info.tags[tag]=true
   end
  end
 end
 -- the encyclopedia's library of the class ('shiptypes_m' for ship_m) holds the hull's storage capacity
 local size=tostring(info.class):gsub('^ship_','')
 local found,entry=pcall(env.GetLibraryEntry,'shiptypes_'..size,macro)
 if found and type(entry)=='table' then
  info.capacity=tonumber(entry.storagecapacity)
 end
 local counted,people=pcall(function()
  return tonumber(ctx.C.GetPeopleCapacity(0,macro,false))
 end)
 info.people=counted and people or 0
 local priced,price=pcall(function()
  local ware=env.GetMacroData(macro,'ware')
  return tonumber(ctx.C.GetBuildWarePrice(station,ware or ''))
 end)
 info.price=priced and price or 0
 return info
end

-- Whether the macro has what the need asks for.
function M.ship_macro_fits(info,need)
 for tag in pairs(need.tags) do
  -- a universal storage holds every kind
  if not (info.tags[tag] or info.tags.universal) then
   return false
  end
 end
 if need.people and (info.people<need.people or not M.BOT_SHIP_PEOPLE_CLASSES[info.class]) then
  return false
 end
 return true
end

-- The largest volume the need asks for of any one tag (m3).
local function largest_volume(need)
 local largest=0
 for _,volume in pairs(need.volumes) do
  largest=math.max(largest,volume)
 end
 return largest
end

-- Whether a person may buy the hull here, as the ship configuration's licence check decides it (a hull it locks has
-- no Confirm): nil when they may, else the reason: 'no_licence' (the ware's trade licence of the yard's owner, which
-- also asks the player's standing with that faction), 'locked' (a blueprint sold only to the owner, a research not
-- done, a limited hull) or 'unread' (the ware or the licence cannot be read: the bot buys nothing it cannot check).
function M.ship_macro_refusal(ctx,macro,owner)
 local env=ctx.env
 local read,ware=pcall(env.GetMacroData,macro,'ware')
 if not read or type(ware)~='string' or ware=='' then
  return 'unread'
 end
 local ok,licence,blueprint_only,precursors,limited=pcall(env.GetWareData,ware,'tradelicence','isblueprintsaleonly',
  'productionresearchprecursors','islimited')
 if not ok then
  return 'unread'
 end
 -- the yard is not the player's: a blueprint-only hull is not sold, a limited one is left out (its count is the menu's)
 if blueprint_only==true or limited==true then
  return 'locked'
 end
 for _,research in ipairs(type(precursors)=='table' and precursors or {}) do
  local asked,done=pcall(function()
   return ctx.C.HasResearched(research)
  end)
  if not (asked and done) then
   return 'locked'
  end
 end
 if type(licence)=='string' and licence~='' then
  local checked,has=pcall(env.HasLicence,'player',licence,owner)
  if not checked then
   return 'unread'
  end
  if not has then
   return 'no_licence'
  end
 end
 return nil
end

-- The macros this station builds that fit and that a person may buy there, best first: a freighter (purpose trade)
-- before others, a hold that is big enough before one that is not, the preferred class, then the cheaper hull. Its
-- second answer: the fitting macros left out by M.ship_macro_refusal, counted by reason ({no_licence=<n>, ...}).
function M.ship_macros(ctx,station,need,owner)
 M.ship_declare()
 local C=ctx.C
 local skipped={}
 local ok,count=pcall(function()
  return tonumber(C.GetNumContainerBuilderMacros(station))
 end)
 if not ok or not count or count==0 then
  return {},skipped
 end
 local buffer=ffi.new('const char*[?]',count)
 count=tonumber(C.GetContainerBuilderMacros(buffer,count,station)) or 0
 local wanted=largest_volume(need)
 local fitting={}
 for i=0,count-1 do
  local info=M.ship_macro_info(ctx,station,ffi.string(buffer[i]))
  if M.ship_macro_fits(info,need) then
   local refusal=M.ship_macro_refusal(ctx,info.macro,owner)
   if refusal then
    skipped[refusal]=(skipped[refusal] or 0)+1
   else
    info.big_enough=(info.capacity==nil) or info.capacity>=wanted
    fitting[#fitting+1]=info
   end
  end
 end
 table.sort(fitting,function(first,second)
  local first_trade=first.purpose=='trade'
  local second_trade=second.purpose=='trade'
  if first_trade~=second_trade then
   return first_trade
  end
  if first.big_enough~=second.big_enough then
   return first.big_enough
  end
  if first.rank~=second.rank then
   return first.rank<second.rank
  end
  if first.price~=second.price then
   return first.price<second.price
  end
  return first.macro<second.macro
 end)
 return fitting,skipped
end

-- The skipped counts as row words, sorted: 'no_licence=2 locked=1' ('' for none).
function M.ship_skip_words(skipped)
 local parts={}
 for reason,count in pairs(skipped or {}) do
  parts[#parts+1]=reason..'='..count
 end
 table.sort(parts)
 return table.concat(parts,' ')
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What it costs.

-- One loadout entry's field, or nil (a cdata struct without it, or a Lua table, as tests make).
local function field(entry,name)
 local ok,value=pcall(function()
  return entry[name]
 end)
 if ok then
  return value
 end
 return nil
end

-- A text field of a loadout entry ('' for none).
local function text_field(entry,name)
 local value=field(entry,name)
 if value==nil then
  return ''
 end
 if type(value)=='string' then
  return value
 end
 return ffi.string(value)
end

-- The station's price of a ware (0 unknown).
local function ware_price(ctx,station,ware)
 if ware==nil or ware=='' then
  return 0
 end
 local ok,price=pcall(function()
  return tonumber(ctx.C.GetBuildWarePrice(station,ware))
 end)
 return ok and price or 0
end

-- The station's price of a macro's ware (0 unknown).
local function macro_price(ctx,station,macro)
 if macro=='' then
  return 0
 end
 local ok,ware=pcall(ctx.env.GetMacroData,macro,'ware')
 if not ok then
  return 0
 end
 return ware_price(ctx,station,ware)
end

-- The price of a loadout's parts at the station, as the ship configuration adds them: each part's ware at the
-- station's build price, times its count or amount.
function M.ship_loadout_price(ctx,station,loadout)
 local total=0
 for _,part in ipairs(M.BOT_SHIP_LOADOUT_PARTS) do
  local count=tonumber(field(loadout,'num'..part.list)) or 0
  local list=field(loadout,part.list)
  if count>0 and list~=nil then
   for i=0,count-1 do
    local entry=list[i]
    local units=part.count and (tonumber(field(entry,part.count)) or 1) or 1
    local price
    if part.ware then
     price=ware_price(ctx,station,text_field(entry,'ware'))
    else
     price=macro_price(ctx,station,text_field(entry,'macro'))
    end
    total=total+units*price
   end
  end
 end
 local thruster=field(loadout,'thruster')
 if thruster~=nil then
  total=total+macro_price(ctx,station,text_field(thruster,'macro'))
 end
 return total
end

-- What the Confirm pays for the hull and the loadout the build op uses (the build tools' loadout of the macro at the
-- station, its default level): the price and false; when the loadout is not read (M.BOT_SHIP_PRICE_LOADOUT off) or
-- cannot be read, the hull's price times M.BOT_SHIP_PRICE_FACTOR and true (estimated).
function M.ship_price(ctx,station,info)
 local hull=tonumber(info.price) or 0
 if hull<=0 then
  return M.BOT_SHIP_PRICE_DEFAULT,true
 end
 local build=ctx.tools.build
 local tools=build and build.tools
 if not (M.BOT_SHIP_PRICE_LOADOUT and tools and tools.loadout) then
  return math.ceil(hull*M.BOT_SHIP_PRICE_FACTOR),true
 end
 local ok,parts=pcall(function()
  local loadout=tools.loadout(station,info.macro)
  if type(loadout)~='cdata' and type(loadout)~='table' then
   error('no loadout')
  end
  return M.ship_loadout_price(ctx,station,loadout)
 end)
 if not ok then
  return math.ceil(hull*M.BOT_SHIP_PRICE_FACTOR),true
 end
 local total=hull+parts
 -- the menus round a total trade price; a missing round leaves it as it is
 local rounded,value=pcall(ctx.env.RoundTotalTradePrice,total)
 if rounded and tonumber(value) then
  total=tonumber(value)
 end
 return math.ceil(total),false
end

-- The places to look for a shipyard, nearest first: the ship's sector, its cluster, then every known cluster.
local function search_spaces(ctx)
 local env=ctx.env
 local spaces={}
 local ship=ctx.lua_id(ctx.ship)
 local ok,sector,cluster=pcall(env.GetComponentData,ship,'sectorid','clusterid')
 if ok and sector then
  spaces[#spaces+1]={space=sector,scope='sector'}
 end
 if ok and cluster then
  spaces[#spaces+1]={space=cluster,scope='cluster'}
 end
 local listed,clusters=pcall(env.GetClusters,true)
 for _,other in ipairs(listed and type(clusters)=='table' and clusters or {}) do
  if not (cluster and digits_of(ctx,other)==digits_of(ctx,cluster)) then
   spaces[#spaces+1]={space=other,scope='galaxy'}
  end
 end
 return spaces
end

-- The shipyards and wharfs the player may dock at, nearest first: {{id=<UniverseID>, lua, digits, scope, distance,
-- owner=<the owner faction, whose licences the hulls ask for>}}.
function M.ship_yards(ctx)
 local env=ctx.env
 local out={}
 local seen={}
 for _,place in ipairs(search_spaces(ctx)) do
  local found,stations=pcall(env.GetContainedStations,place.space,true)
  local level={}
  for _,station in ipairs(found and type(stations)=='table' and stations or {}) do
   local digits=digits_of(ctx,station)
   local read,shipyard,wharf,enemy,owner=pcall(env.GetComponentData,station,'isshipyard','iswharf','isenemy','owner')
   if read and (shipyard or wharf) and not enemy and not seen[digits] then
    seen[digits]=true
    local id=ctx.u64(digits)
    local distance=-1
    if place.scope=='sector' then
     distance=tonumber(ctx.C.GetDistanceBetween(ctx.ship,id)) or -1
    end
    level[#level+1]={id=id,lua=ctx.lua_id(digits),digits=digits,scope=place.scope,distance=distance,owner=owner}
   end
  end
  table.sort(level,function(first,second)
   if first.distance~=second.distance then
    return first.distance<second.distance
   end
   return first.digits<second.digits
  end)
  for _,yard in ipairs(level) do
   out[#out+1]=yard
  end
 end
 return out
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The ship once it is ordered.

-- The player's build tasks at the station: {{component=<digits>, macro, building=<true in progress>}}.
function M.ship_tasks(ctx,station)
 M.ship_declare()
 local C=ctx.C
 local tasks={}
 for _,in_progress in ipairs({true,false}) do
  local count=tonumber(C.GetNumBuildTasks(station,0,in_progress,false)) or 0
  if count>0 then
   local buffer=ffi.new('BuildTaskInfo[?]',count)
   count=tonumber(C.GetBuildTasks(buffer,count,station,0,in_progress,false)) or 0
   for i=0,count-1 do
    local faction=buffer[i].factionid~=nil and ffi.string(buffer[i].factionid) or ''
    if faction=='player' then
     tasks[#tasks+1]={component=ctx.plain(buffer[i].component),macro=buffer[i].macro~=nil and ffi.string(buffer[i].macro) or '',
      building=in_progress}
    end
   end
  end
 end
 return tasks
end

-- The player faction's ships, as a set of digits (the fleet list of the stock menus: a ship on the slip counts).
function M.ship_fleet(ctx)
 M.ship_declare()
 local C=ctx.C
 local fleet={}
 local count=tonumber(C.GetNumAllFactionShips('player')) or 0
 if count>0 then
  local buffer=ffi.new('UniverseID[?]',count)
  count=tonumber(C.GetAllFactionShips(buffer,count,'player')) or 0
  for i=0,count-1 do
   fleet[ctx.plain(buffer[i])]=true
  end
 end
 return fleet
end

-- A ship of the fleet that was not there before and is of the macro: its digits, or nil.
function M.ship_new_one(ctx,before,macro)
 for digits in pairs(M.ship_fleet(ctx)) do
  if not before[digits] then
   local ok,ship_macro=pcall(ctx.env.GetComponentData,ctx.lua_id(digits),'macro')
   if ok and ship_macro==macro then
    return digits
   end
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Getting into it.

-- The transporter's targets from where the player is: {{component=<UniverseID>, connection=<text>}}. The probe's own
-- list when the tools have it (it asks with the connection under the walking player too), else the menu's read from
-- the player's container and room.
function M.ship_transport_targets(ctx)
 local tools=ctx.tools
 if tools.transport_targets then
  local ok,targets=pcall(tools.transport_targets)
  if ok and type(targets)=='table' then
   return targets
  end
 end
 M.ship_declare()
 local C=ctx.C
 local player=C.GetPlayerID()
 local best={}
 for _,from in ipairs({C.GetPlayerContainerID(),C.GetContextByClass(player,'room',false)}) do
  if tonumber(from)~=0 then
   local here=ffi.new('UIComponentSlot')
   here.component=from
   here.connection=''
   local count=tonumber(C.GetNumValidTransporterTargets2(from,here)) or 0
   if count>#best then
    local buffer=ffi.new('UIComponentSlot[?]',count)
    count=tonumber(C.GetValidTransporterTargets2(buffer,count,from,here)) or 0
    local list={}
    for i=0,count-1 do
     list[#list+1]={component=buffer[i].component,connection=buffer[i].connection~=nil and ffi.string(buffer[i].connection) or ''}
    end
    best=list
   end
  end
 end
 return best
end

-- A transporter target as the call takes it.
function M.ship_slot(target)
 local slot=ffi.new('UIComponentSlot')
 slot.component=target.component
 slot.connection=target.connection
 return slot
end

-- The target on the new ship (its cockpit first), or nil; and else a target on the station (from there the station's
-- transporter lists the ships docked at it), or nil.
function M.ship_transport_pick(ctx,ship_digits,station_digits)
 local C=ctx.C
 local on_ship
 local on_station
 for _,target in ipairs(M.ship_transport_targets(ctx)) do
  if target.connection and target.connection~='' then
   local ship=ctx.plain(C.GetContextByClass(target.component,'ship',true))
   if ship==ship_digits then
    local ok,room=pcall(C.GetRoomForTransporter,M.ship_slot(target))
    local cockpit=ok and tonumber(room)~=0 and C.IsComponentClass(room,'cockpit')
    if cockpit or not on_ship then
     on_ship=target
    end
    if cockpit then
     break
    end
   elseif station_digits and not on_station and ship=='0' then
    local station=ctx.plain(C.GetContextByClass(target.component,'station',true))
    if station==station_digits then
     on_station=target
    end
   end
  end
 end
 return on_ship,on_station
end

-- Whether an action type names a seat.
local function seat_type(text)
 local lower=tostring(text):lower()
 for _,word in ipairs(M.BOT_SHIP_SEAT_WORDS) do
  if lower:find(word,1,true) then
   return true
  end
 end
 return false
end

-- The actions of one component slot: {{id, type, text, possible}}. `possible` is not asked of them: for the seat it
-- reads the crosshair (presentation/ui/menus/ui_compslot.h 'crosshair'), and the compslot apply answers it yes on every client.
local function slot_actions(ctx,component,connection)
 local C=ctx.C
 local slot=ffi.new('UIComponentSlot')
 slot.component=component
 slot.connection=connection
 local count=tonumber(C.GetNumCompSlotPlayerActions(slot)) or 0
 if count==0 then
  return slot,{}
 end
 local buffer=ffi.new('UIAction[?]',count)
 count=tonumber(C.GetCompSlotPlayerActions(buffer,count,slot)) or 0
 local actions={}
 for i=0,count-1 do
  actions[#actions+1]={id=tonumber(buffer[i].id),possible=buffer[i].ispossible,
   type=buffer[i].type~=nil and ffi.string(buffer[i].type) or '',text=buffer[i].text~=nil and ffi.string(buffer[i].text) or ''}
 end
 return slot,actions
end

-- The components a seat can be a slot of, as the target monitor asks them (a ship or a cockpit): the player's cockpit,
-- the room it stands in, and the new ship; each once, none that is 0.
local function seat_components(ctx,ship_digits)
 local C=ctx.C
 local player=C.GetPlayerID()
 local out={}
 local seen={}
 local function add(component)
  local digits=ctx.plain(component)
  if digits~='0' and not seen[digits] then
   seen[digits]=true
   out[#out+1]=ctx.u64(digits)
  end
 end
 for _,class in ipairs({'cockpit','room'}) do
  local ok,component=pcall(C.GetContextByClass,player,class,false)
  if ok then
   add(component)
  end
 end
 if ship_digits then
  add(ship_digits)
 end
 return out
end

-- The connection names asked on a component: the probe's list of its connections when the tools have one, the
-- names of M.BOT_SHIP_SEAT_NAMES, then ConnectionNN.
local function seat_connections(ctx,component)
 local names={}
 local tools=ctx.tools
 if tools.seat_connections then
  local ok,listed=pcall(tools.seat_connections,component)
  for _,name in ipairs(ok and type(listed)=='table' and listed or {}) do
   names[#names+1]=name
  end
 end
 for _,name in ipairs(M.BOT_SHIP_SEAT_NAMES) do
  names[#names+1]=name
 end
 for n=1,M.BOT_SHIP_SEAT_CONNECTIONS do
  names[#names+1]=string.format('Connection%02d',n)
  names[#names+1]=string.format('connection%02d',n)
 end
 return names
end

-- The control position of a slot (the target monitor's read): its type ('' none), or nil when X4 cannot be asked.
local function control_position(ctx,component,connection)
 local ok,answer=pcall(function()
  return ctx.C.GetCompSlotControlPosition(component,connection)
 end)
 if not ok then
  return nil
 end
 if answer==nil then
  return ''
 end
 return ffi.string(answer)
end

-- The seat's action on a slot: the one whose type names a seat; on a known control position (`position` not nil)
-- else its only action; nil for none.
local function seat_action(actions,position)
 for _,action in ipairs(actions) do
  if seat_type(action.type) then
   return action
  end
 end
 if position and #actions==1 then
  return actions[1]
 end
 return nil
end

-- The pilot's seat where the player is: {slot=<UIComponentSlot>, id=<action>, type=<text>, connection, position=<the
-- control position>, possible}, or nil. A slot is a seat when X4 names a control position for it
-- (GetCompSlotControlPosition, as the target monitor reads it); a pilot's position ('aipilot') wins over another one.
-- When the read cannot be asked at all, a slot whose action type names a seat counts.
-- want (optional): a control position's name part ('gunner', 'engineering', ...): that post's seat, nil when the ship has none;
-- without it the pilot's seat first, else another seat.
function M.ship_seat(ctx,ship_digits,want)
 M.ship_declare()
 local other
 for _,component in ipairs(seat_components(ctx,ship_digits)) do
  for _,connection in ipairs(seat_connections(ctx,component)) do
   -- nil: the read cannot be asked, so only an action that names a seat counts
   local position=control_position(ctx,component,connection)
   if position~='' then
    local slot,actions=slot_actions(ctx,component,connection)
    local action=seat_action(actions,position)
    if action then
     -- the table keeps the connection's text alive while the slot points at it
     local seat={slot=slot,id=action.id,type=action.type,connection=connection,position=position or '?',
      possible=action.possible}
     if want then
      if position and position:lower():find(want,1,true) then return seat end
     elseif position==nil or position:lower():find('pilot',1,true) then
      return seat
     else
      other=other or seat
     end
    end
   end
  end
 end
 return not want and other or nil
end
