-- The fleet (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 97, after the hunt and the rules
-- of their own at 93-96, before the hold (98: the await of its own deliver step is this rule's) and the guidance
-- flight): a mission that wants ships of the player's put at a place and handed over (md RML_Deliver_Fleet:
-- GM_GetExactFleet of the war and trade subscriptions, the story deliveries). Its objective is objective.deliver on a
-- sector with an offset and a radius, so the built-in place rule only flew the player's own ship there and waited
-- (playbooks of 23 Nov: missing buy_ship, deliver_ships). A person reads the briefing, buys the ships at a shipyard,
-- sends them to the spot, gets out of the circle when its own ship is one of them, and hands them over when the client
-- calls. So does the bot, one step a reading:
--  1. what is wanted, once per objective step: the ships the mission lists for the shipyards (GetRequestedMissionShips: a
--     macro, its mission loadout, the amount) and the briefing's lines "<N>x <name>" (a ship's name, a ship type's
--     name such as Frigate, or the plain "Ship"/"Ships" that any ship matches); read only
--  2. buying: for each wanted kind the ships it still lacks, one purchase a reading, at a shipyard that builds it and
--     sells to the player (the interact menu's "Buy ships" conditions: canbuildships, a ship trader, a dock, the owner
--     sells ships to the player, not hostile; the configuration menu's: no blueprint-only, limited or research-locked
--     hull, the trade licence held), in the mission's sector first, then the player's, then anywhere, the cheapest hull
--     first. The purchase is the ship configuration's Confirm through the build family's script op 'buy' (pay, then
--     AddBuildTask6 with the mission's loadout or the yard's high preset, named "MT Fleet <mission> <kind>"): captured
--     and run on every client. Not enough money: the Wallet cheat (credits are allowed), the purchase only at a reading
--     the money is there (a person's Confirm is disabled below the price: the row says short, and the Wallet is tried
--     again a few readings later, M.BOT_FLEET_WALLET_TRIES times for a purchase). A purchase that is refused marks
--     that yard and hull, and the next one is tried.
--  3. the place: the guidance autopilot (ctx.fly_guidance, as rule place); arrived in the mission's sector, the ship's
--     position is the spot
--  4. orders: every bought ship that is built and has a pilot gets the interact menu's "Fly to" (MoveWait) to the spot,
--     a few hundred metres apart (Lua CreateOrder, the orders family's capture, as the script op 'move'); a ship that
--     stands still away from the spot for M.BOT_FLEET_ORDER_AGAIN readings is ordered again
--  5. the player's own ship counted (objective.disembark): out of the circle by the throttle keys
--  6. the hand-over (objective.await, or the briefing's interaction button): the button
--     (MissionBriefingInteractButtonClicked, the missions family's capture); without a talk after M.BOT_TRY_READINGS
--     readings the client's call is answered (RaisePlayerInteractionEvent, captured); in the talk the left choice of the
--     accept/decline pair (option 2 of the dialog's six: RML_Deliver_Fleet's transfer_accept is position left)
-- Scope: the wanted ships are bound to the objective step they were read at (RML_Deliver_Fleet keeps its $StartStep for
-- its deliver, disembark, await and wait objectives); on another step the rule lets go (the throttle taps it gave are
-- braked first), and a later step of the same mission is taken again only when its objective is deliver, disembark
-- or await (a story's later 'wait' or place step is not this rule's).
-- Feedback: all bought ships at the spot that leave the progress where it was for M.BOT_FLEET_COUNT_READINGS readings
-- make one need (by turns) buy its next way: the yards and hulls bought for it are marked failed and another hull is
-- bought (another hull of that type first for a type line, another yard for a listed macro), as a new try with its own
-- name; the ships of the old try stay where they are.
-- What the briefing says (md GM_GetExactFleet.ConstructFleetRequirementsText): '<N>x <macro name>' for a macro need,
-- '<N>x <ship type name>' for a type need, the plain "Ship"/"Ships" (30004/1050, 1051) for a need with no macro, type
-- or class, which any ship matches; a class-only need writes no line at all (its text is commented out), so it is not
-- found here (story_research_welfare_1 Get_Race_Ship: class, speed and yaw checks: a plot rule's).
-- MP: rules run on the player's own client; the mission counts faction.player's ships at the spot (coop: any player's
-- ship counts); the bot orders only the ships it bought itself (named with its mission's ID).
-- Rows: action=fleet_... (what was bought where and for how much, the orders, the hand-over's way).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_FLEET_LEVEL=1.0            -- the yard's preset bought without a mission loadout (1: the high one, every slot filled)
M.BOT_FLEET_PRICE_SPARE=1.05     -- paid on top of the hull's and the equipment's prices (crew, discounts)
M.BOT_FLEET_PRICE_FALLBACK=3     -- the hull's price times this when the equipment's prices cannot be read
M.BOT_FLEET_WALLET_SPARE=1.25    -- the Wallet cheat gives this times what is missing
M.BOT_FLEET_WALLET_TRIES=3       -- Wallet cheats for one purchase at most (a cheat that pays nothing is tried again)
M.BOT_FLEET_WALLET_WAIT=3        -- readings short of money after a Wallet cheat before the next one
M.BOT_FLEET_SPREAD=400           -- metres between the ships' places at the spot
M.BOT_FLEET_NEAR=4000            -- metres from the spot: there (the mission's circle is 5 km by default)
M.BOT_FLEET_LEAVE=7000           -- metres from the spot the player's own ship goes when it was counted
M.BOT_FLEET_ORDER_AGAIN=15       -- readings an ordered ship may stand still away from the spot before the order again
M.BOT_FLEET_STUCK=50             -- metres: moved less than this between two readings is standing still
M.BOT_FLEET_COUNT_READINGS=10    -- readings all ships stand at the spot without progress before a need's next hull
M.BOT_FLEET_ARRIVED=2            -- readings of 'guidance arrived' in the mission's sector before the spot is taken
M.BOT_FLEET_NAME='MT Fleet'      -- the bought ships' names begin so (then the mission's ID and the kind's number)
-- the classes a plain "Ship(s)" need takes (any ship matches it)
M.BOT_FLEET_CLASSES={ship_s=true,ship_m=true,ship_l=true,ship_xl=true}
M.BOT_FLEET_ACCEPT_OPTION=2      -- the dialog's left choice (positions 315, 270, 225, 45, 90, 135 degrees: 2 is left)
M.BOT_FLEET_DECLINE_OPTION=5     -- the dialog's right choice
M.BOT_FLEET_SHIP_TEXT_PAGE=30004 -- the briefing's plain "Ship" (1050) and "Ships" (1051) of a class requirement
M.BOT_FLEET_SHIP_TEXT_IDS={1050,1051}
-- X4's objective types this rule takes when the reader names one (an empty type is taken too: older builds name none)
M.BOT_FLEET_OBJECTIVES={deliver=true,await=true,disembark=true,wait=true}
-- a later step of a mission whose fleet step has ended is taken again only with one of these (a fleet step's own)
M.BOT_FLEET_STEP_OBJECTIVES={deliver=true,await=true,disembark=true}
-- The factions whose shipyards are looked at (the player's own are left: they build at no price, a different menu).
M.BOT_FLEET_FACTIONS={'argon','antigone','paranid','holyorder','teladi','ministry','split','freesplit','terran','pioneers',
 'boron','hatikvah','alliance','trinity','scaleplate','buccaneers','court','fallensplit','loanshark','scavenger','yaki',
 'kaori','smuggler'}

local GOLDEN_ANGLE=2.399963      -- radians between two ships' places at the spot: places that do not line up

local DECLARATIONS={
 {'typedef','typedef struct { MissionID missionid; const char* macroname; uint32_t amount; } MissionShipDeliveryInfo;'},
 {'typedef','typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;'},
 {'typedef','typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;'},
 {'GetNumRequestedMissionShips','uint32_t GetNumRequestedMissionShips(void);'},
 {'GetRequestedMissionShips','uint32_t GetRequestedMissionShips(MissionShipDeliveryInfo* result, uint32_t resultlen);'},
 {'GetMissionIDDetails','MissionDetails GetMissionIDDetails(uint64_t missionid);'},
 {'GetNumContainerBuilderMacros','uint32_t GetNumContainerBuilderMacros(UniverseID containerid);'},
 {'GetContainerBuilderMacros','uint32_t GetContainerBuilderMacros(const char** result, uint32_t resultlen, UniverseID containerid);'},
 {'GetMacroClass','const char* GetMacroClass(const char* macroname);'},
 {'GetBuildWarePrice','int64_t GetBuildWarePrice(UniverseID containerid, const char* warename);'},
 {'CanBuildMissionLoadout','bool CanBuildMissionLoadout(UniverseID containerid, MissionID missionid, const char* uimacroname);'},
 {'GetNumAllFactionShips','uint32_t GetNumAllFactionShips(const char* factionid);'},
 {'GetAllFactionShips','uint32_t GetAllFactionShips(UniverseID* result, uint32_t resultlen, const char* factionid);'},
 {'GetComponentName','const char* GetComponentName(UniverseID componentid);'},
 {'GetObjectPositionInSector','UIPosRot GetObjectPositionInSector(UniverseID objectid);'},
 {'GetMissionBriefingButton','const char* GetMissionBriefingButton(MissionID missionid);'},
 {'MissionBriefingInteractButtonClicked','void MissionBriefingInteractButtonClicked(MissionID missionid);'},
 {'IsOrderSelectableFor','bool IsOrderSelectableFor(const char* orderdefid, UniverseID controllableid);'},
 -- the mission loadout's calls need the stock menus' loadout types (declared by them and by the probe): tried again
 -- at each use until they take
 {'GetMissionLoadout','void GetMissionLoadout(UILoadout2* result, MissionID missionid, const char* uimacroname);'},
 {'GetMissionLoadoutCounts','void GetMissionLoadoutCounts(UILoadoutCounts2* result, MissionID missionid, const char* uimacroname);'},
}
local declared={}

-- C[name], or nil when it is not declared (ffi.C raises for an unknown name).
local function c_function(C,name)
 local ok,found=pcall(function()
  return C[name]
 end)
 if ok then
  return found
 end
 return nil
end

-- The declarations this rule calls, each until it took (a C function that is already known is left as it is).
local function declare(C)
 for _,declaration in ipairs(DECLARATIONS) do
  local name=declaration[1]
  if name=='typedef' then
   if not declared[declaration[2]] then
    declared[declaration[2]]=true
    pcall(ffi.cdef,declaration[2])
   end
  elseif not declared[name] then
   if c_function(C,name)==nil then
    pcall(ffi.cdef,declaration[2])
   end
   declared[name]=c_function(C,name)~=nil or nil
  end
 end
end

-- Text from a C string or a Lua one ('' for none).
local function text_of(value)
 if value==nil then
  return ''
 end
 if type(value)=='string' then
  return value
 end
 local ok,text=pcall(ffi.string,value)
 if ok then
  return text
 end
 return ''
end

-- A call's first answer, nil when it raises.
local function try(fn,...)
 local ok,answer=pcall(fn,...)
 if ok then
  return answer
 end
 return nil
end

-- The per-mission state (ctx.state.fleet), new for a new mission. The throttle taps the rule gave are kept apart
-- (ctx.state.fleet_taps): they outlive the mission's state until they are braked.
local function fleet_state(ctx)
 local fleet=ctx.state.fleet
 if not fleet or fleet.mission~=ctx.mission.id then
  fleet={mission=ctx.mission.id,checked={},needs=nil,step=nil,finished=false,brake_only=false,yards=nil,bought={},
   used={},failed={},wallet={},ordered={},last_place={},still={},arrived=0,point=nil,count_wait=0,
   count_progress=nil,reject_next=0,hand_wait=0,hand_way=0}
  ctx.state.fleet=fleet
 end
 ctx.state.fleet_taps=ctx.state.fleet_taps or 0
 return fleet
end

-- The step the needs were read at has ended: the needs and what was done for them are let go.
local function drop_needs(fleet)
 fleet.needs=nil
 fleet.step=nil
 fleet.finished=true
 fleet.point=nil
 fleet.arrived=0
 fleet.hand_way=0
 fleet.hand_wait=0
 fleet.count_wait=0
 fleet.count_progress=nil
end

-- A macro's data the rule needs, read once: name, ship type name, ware, class.
local function macro_data(ctx,macro)
 local cache=ctx.state.fleet_macros or {}
 ctx.state.fleet_macros=cache
 if cache[macro] then
  return cache[macro]
 end
 local ok,name,typename,ware=pcall(ctx.env.GetMacroData,macro,'name','shiptypename','ware')
 local class=try(function()
  return text_of(ctx.C.GetMacroClass(macro))
 end)
 local data={
  name=ok and name and tostring(name) or '',
  typename=ok and typename and tostring(typename) or '',
  ware=ok and ware or nil,
  class=class or '',
 }
 cache[macro]=data
 return data
end

-- An object's sector as digits ('' when it cannot be read).
local function sector_digits(ctx,sector)
 if not sector then
  return ''
 end
 return ctx.plain(ctx.env.ConvertIDTo64Bit(sector))
end

-- The hulls a yard builds (the configuration menu's purchase list).
local function builder_macros(ctx,yard_id)
 local C=ctx.C
 local macros={}
 local count=try(function()
  return tonumber(C.GetNumContainerBuilderMacros(yard_id))
 end)
 if not count or count<=0 then
  return macros
 end
 local buffer=ffi.new('const char*[?]',count)
 count=tonumber(C.GetContainerBuilderMacros(buffer,count,yard_id)) or 0
 for i=0,count-1 do
  macros[#macros+1]=text_of(buffer[i])
 end
 return macros
end

-- Whether the interact menu offers "Buy ships" at this station: it builds, has a trader and a dock, its owner sells
-- ships to the player, and it is not hostile.
local function sells_ships(ctx,station)
 local ok,canbuild,trader,isdock,owner,enemy=pcall(ctx.env.GetComponentData,station,'canbuildships','shiptrader','isdock','owner','isenemy')
 if not (ok and canbuild and trader and isdock) or enemy==true then
  return nil
 end
 local sells=try(ctx.env.GetFactionData,owner,'doessellshipstoplayer')
 if not sells then
  return nil
 end
 return owner
end

-- The shipyards and wharves that sell ships to the player: {id, lua, digits, owner, sector, macros}; read once per
-- mission.
function M.fleet_yards(ctx)
 local fleet=fleet_state(ctx)
 if fleet.yards then
  return fleet.yards
 end
 local env=ctx.env
 local yards={}
 for _,faction in ipairs(M.BOT_FLEET_FACTIONS) do
  local stations=try(env.GetContainedStationsByOwner,faction,nil,true)
  for _,station in ipairs(type(stations)=='table' and stations or {}) do
   local owner=sells_ships(ctx,station)
   if owner then
    local digits=ctx.plain(env.ConvertIDTo64Bit(station))
    local id=ctx.u64(digits)
    local sector=try(env.GetComponentData,station,'sectorid')
    yards[#yards+1]={id=id,lua=station,digits=digits,owner=owner,sector=sector_digits(ctx,sector),
     macros=builder_macros(ctx,id)}
   end
  end
 end
 fleet.yards=yards
 return yards
end

-- Whether the configuration menu lets the player buy this hull from this owner (menu.checkLicence: blueprint-only,
-- limited, research and licence).
local function may_buy(ctx,macro,owner)
 local data=macro_data(ctx,macro)
 if not data.ware or data.ware=='' then
  return false
 end
 local ok,licence,blueprintonly,research,limited=pcall(ctx.env.GetWareData,data.ware,'tradelicence','isblueprintsaleonly',
  'productionresearchprecursors','islimited')
 if not ok or blueprintonly or limited then
  return false
 end
 if type(research)=='table' and #research>0 then
  return false
 end
 if type(licence)=='string' and licence~='' then
  local own=ctx.state.fleet_owner or 'player'
  return try(ctx.env.HasLicence,own,licence,owner) and true or false
 end
 return true
end

-- The wanted kinds the mission lists for the shipyards: {kind='macro', macro, amount, loadout=true, name}.
local function requested(ctx)
 local C=ctx.C
 local out={}
 local count=try(function()
  return tonumber(C.GetNumRequestedMissionShips())
 end)
 if not count or count<=0 then
  return out
 end
 local buffer=ffi.new('MissionShipDeliveryInfo[?]',count)
 local got=try(function()
  return tonumber(C.GetRequestedMissionShips(buffer,count))
 end)
 for i=0,(got or 0)-1 do
  local macro=text_of(buffer[i].macroname)
  if ctx.plain(buffer[i].missionid)==ctx.mission.id and macro~='' then
   out[#out+1]={kind='macro',macro=macro,amount=tonumber(buffer[i].amount) or 1,loadout=true,
    name=macro_data(ctx,macro).name}
  end
 end
 return out
end

-- The briefing's "<N>x <name>" lines: {amount, name}.
local function briefing_lines(ctx)
 local out={}
 local details=try(ctx.C.GetMissionIDDetails,ctx.mid)
 if details==nil then
  return out
 end
 local text=text_of(details.missionDescription)
 for line in (text..'\n'):gmatch('([^\n]*)\n') do
  local amount,name=line:match('^%s*(%d+)x%s+(.-)%s*$')
  if amount and name~='' then
   out[#out+1]={amount=tonumber(amount),name=name}
  end
 end
 return out
end

-- The briefing's own words for "Ship" and "Ships" (a class requirement it does not name).
local function plain_ship_words(ctx)
 local words={}
 if not ctx.env.ReadText then
  return words
 end
 for _,id in ipairs(M.BOT_FLEET_SHIP_TEXT_IDS) do
  local text=try(ctx.env.ReadText,M.BOT_FLEET_SHIP_TEXT_PAGE,id)
  if type(text)=='string' and text~='' then
   words[text]=true
  end
 end
 return words
end

-- What the mission wants: the listed macros, then the briefing's lines that name a ship or a ship type some yard
-- builds, or the plain "Ship"/"Ships" (any class). nil when nothing of it is ships.
function M.fleet_needs(ctx)
 local needs=requested(ctx)
 local lines=briefing_lines(ctx)
 if #lines==0 then
  return #needs>0 and needs or nil
 end
 local listed={}
 for _,need in ipairs(needs) do
  listed[need.name]=true
 end
 local plain_ship=plain_ship_words(ctx)
 local names={}
 for _,yard in ipairs(M.fleet_yards(ctx)) do
  for _,macro in ipairs(yard.macros) do
   local data=macro_data(ctx,macro)
   names[data.name]=true
   names[data.typename]=true
  end
 end
 for _,line in ipairs(lines) do
  if listed[line.name] then
   -- the line of a listed macro: that need already
  elseif plain_ship[line.name] then
   needs[#needs+1]={kind='any',amount=line.amount,name=line.name}
  elseif names[line.name] then
   needs[#needs+1]={kind='name',amount=line.amount,name=line.name}
  end
 end
 return #needs>0 and needs or nil
end

-- A need's key: its number, and the try after the first ('2.3': need 2, its third try).
local function need_key(index,need)
 local try=need.try or 1
 if try>1 then
  return index..'.'..try
 end
 return tostring(index)
end

-- Whether a hull is of the kind a need wants.
local function fits(ctx,need,macro)
 if need.kind=='macro' then
  return macro==need.macro
 end
 local data=macro_data(ctx,macro)
 if need.kind=='name' then
  return data.name==need.name or data.typename==need.name
 end
 return M.BOT_FLEET_CLASSES[data.class]==true
end

-- The name the bot gives the ships it buys for a need of this mission (its key: a new try, new names).
local function ship_name(ctx,index,need)
 return M.BOT_FLEET_NAME..' '..ctx.mission.id..' '..need_key(index,need)
end

-- The ships this bot bought for this mission and need (by their names), built: {id, lua, digits, macro}.
local function bought_ships(ctx,index,need)
 local C=ctx.C
 local out={}
 local owner=ctx.state.fleet_owner or 'player'
 local count=try(function()
  return tonumber(C.GetNumAllFactionShips(owner))
 end)
 if not count or count<=0 then
  return out
 end
 local buffer=ffi.new('UniverseID[?]',count)
 count=tonumber(C.GetAllFactionShips(buffer,count,owner)) or 0
 local name=ship_name(ctx,index,need)
 for i=0,count-1 do
  local id=buffer[i]
  if text_of(C.GetComponentName(id))==name then
   local digits=ctx.plain(id)
   local lua=ctx.lua_id(digits)
   local macro=try(ctx.env.GetComponentData,lua,'macro')
   if macro and fits(ctx,need,macro) then
    out[#out+1]={id=id,lua=lua,digits=digits,macro=macro}
   end
  end
 end
 return out
end

-- Whether a yard can build the mission's own loadout of a listed macro (a call that cannot be made leaves it in).
local function builds_mission_loadout(ctx,yard,macro)
 local ok,can=pcall(function()
  return ctx.C.CanBuildMissionLoadout(yard.id,ctx.mid,macro)
 end)
 if not ok then
  return true
 end
 return can and true or false
end

-- Yards and hulls for a need, best first: a hull not yet left uncounted for it, then in the mission's sector, then the
-- player's, then anywhere; the cheapest hull first. {yard, macro, hull, tier, rejected}.
local function candidates(ctx,need,fleet)
 local list={}
 local own_sector=ctx.state.fleet_own_sector
 for _,yard in ipairs(M.fleet_yards(ctx)) do
  for _,macro in ipairs(yard.macros) do
   local usable=fits(ctx,need,macro) and not fleet.failed[yard.digits..'/'..macro] and may_buy(ctx,macro,yard.owner)
   if usable and need.loadout then
    usable=builds_mission_loadout(ctx,yard,macro)
   end
   if usable then
    local ware=macro_data(ctx,macro).ware
    local hull=try(function()
     return tonumber(ctx.C.GetBuildWarePrice(yard.id,ware))
    end)
    local tier=3
    if yard.sector==ctx.target_id then
     tier=1
    elseif yard.sector==own_sector then
     tier=2
    end
    local rejected=(need.rejected and need.rejected[macro]) or false
    list[#list+1]={yard=yard,macro=macro,hull=hull or 0,tier=tier,rejected=rejected}
   end
  end
 end
 table.sort(list,function(first,second)
  if first.rejected~=second.rejected then
   return second.rejected
  end
  if first.tier~=second.tier then
   return first.tier<second.tier
  end
  if first.hull~=second.hull then
   return first.hull<second.hull
  end
  return first.yard.digits..first.macro<second.yard.digits..second.macro
 end)
 return list
end

-- The loadout a purchase takes: the mission's for a listed macro (as the configuration menu's mission preset), else
-- the yard's generated preset at M.BOT_FLEET_LEVEL.
local function loadout_for(ctx,base,station,macro,need)
 if need.loadout then
  declare(ctx.C)
  local helper=ctx.env.Helper
  if helper and helper.getLoadoutHelper2 then
   local loadout=try(helper.getLoadoutHelper2,ctx.C.GetMissionLoadout,ctx.C.GetMissionLoadoutCounts,'UILoadout2',ctx.mid,macro)
   if loadout then
    return loadout
   end
  end
 end
 return base.loadout(station,macro,nil,M.BOT_FLEET_LEVEL)
end

-- The build price of every fitted part of a loadout at that yard (the configuration menu's equipment lines: weapons,
-- turrets, shields, engines, the thruster, then the ammo, units and software). The crew is not in it: the purchase
-- hires none (the spare covers small differences).
local function parts_price(ctx,yard,loadout)
 local total=0
 local function ware_price(ware,count)
  if ware and ware~='' then
   total=total+(tonumber(ctx.C.GetBuildWarePrice(yard.id,ware)) or 0)*(count or 1)
  end
 end
 local function part(macro,count)
  macro=text_of(macro)
  if macro=='' then
   return
  end
  ware_price(ctx.env.GetMacroData(macro,'ware'),count)
 end
 for _,field in ipairs({{'weapons','numweapons'},{'turrets','numturrets'},{'shields','numshields'},{'engines','numengines'}}) do
  for i=0,(tonumber(loadout[field[2]]) or 0)-1 do
   part(loadout[field[1]][i].macro,1)
  end
 end
 for _,field in ipairs({{'turretgroups','numturretgroups'},{'shieldgroups','numshieldgroups'}}) do
  for i=0,(tonumber(loadout[field[2]]) or 0)-1 do
   part(loadout[field[1]][i].macro,tonumber(loadout[field[1]][i].count) or 1)
  end
 end
 if loadout.thruster then
  part(loadout.thruster.macro,1)
 end
 -- missiles, countermeasures and the like (ammo), drones (units): a macro and an amount each
 for _,field in ipairs({{'ammo','numammo'},{'units','numunits'}}) do
  for i=0,(tonumber(loadout[field[2]]) or 0)-1 do
   part(loadout[field[1]][i].macro,tonumber(loadout[field[1]][i].amount) or 1)
  end
 end
 for i=0,(tonumber(loadout.numsoftware) or 0)-1 do
  ware_price(text_of(loadout.software[i].ware),1)
 end
 return total
end

-- What the configuration menu would ask: the hull's and every fitted part's build price at that yard, a little more.
-- The hull times M.BOT_FLEET_PRICE_FALLBACK only when the parts' prices could not be read (an empty loadout is the
-- hull alone).
local function price_of(ctx,yard,loadout,hull)
 local ok,parts=pcall(parts_price,ctx,yard,loadout)
 local total=hull*M.BOT_FLEET_PRICE_FALLBACK
 if ok then
  total=hull+parts
 end
 return math.ceil(total*M.BOT_FLEET_PRICE_SPARE)
end

-- The build family's tools for a purchase of this need: runtime IDs (the script op takes saved ones) and the need's
-- loadout.
local function purchase_tools(ctx,base,need)
 local proxy=setmetatable({},{__index=base})
 proxy.saved_id=function(id)
  return ctx.u64(id)
 end
 proxy.saved_lua=function(id)
  return ctx.lua_id(id)
 end
 proxy.loadout=function(station,macro)
  return loadout_for(ctx,base,station,macro,need)
 end
 return proxy
end

-- The money for a purchase: nil when the account holds the price (the purchase may go ahead), else the action text:
-- the Wallet cheat (at most M.BOT_FLEET_WALLET_TRIES for this purchase, M.BOT_FLEET_WALLET_WAIT readings apart), or
-- 'short' while the money has not come. A purchase is keyed by the need's key, its number and the yard and hull, so a
-- retry at another yard after a refused one (whose payment may be gone) can cheat again.
local function wallet(ctx,fleet,purchase,price,macro)
 local money=tonumber(try(ctx.env.GetPlayerMoney)) or 0
 if money>=price then
  return nil
 end
 local tries=fleet.wallet[purchase]
 if not tries then
  tries={count=0,wait=0}
  fleet.wallet[purchase]=tries
 end
 local short='fleet buy short money='..money..' price='..price..' wallet='..tries.count
 if tries.count>=M.BOT_FLEET_WALLET_TRIES then
  return short..' spent'
 end
 if tries.count>0 and tries.wait<M.BOT_FLEET_WALLET_WAIT then
  tries.wait=tries.wait+1
  return short
 end
 tries.count=tries.count+1
 tries.wait=0
 local credits=math.ceil((price-money)*M.BOT_FLEET_WALLET_SPARE)
 ctx.cheat('Wallet',{credits=credits})
 return 'fleet wallet credits='..credits..' for='..macro..' try='..tries.count
end

-- One purchase: the yard's hull for a need, paid and ordered through the build family's script op 'buy' (a person's
-- Confirm in the ship configuration); never with less money than the price (the Wallet cheat first).
local function buy(ctx,fleet,index,need,choice)
 local build=ctx.tools.build
 if not build or not build.script then
  return 'fleet buy no_build_family'
 end
 local proxy=purchase_tools(ctx,build.tools or {},need)
 local yard=choice.yard
 local price=price_of(ctx,yard,proxy.loadout(yard.id,choice.macro),choice.hull)
 local key=need_key(index,need)
 local pair=yard.digits..'/'..choice.macro
 local purchase=key..'#'..(fleet.bought[key] or 0)..'@'..pair
 local money=wallet(ctx,fleet,purchase,price,choice.macro)
 if money then
  return money
 end
 local entry={0,'buy',yard.digits,choice.macro,price,ship_name(ctx,index,need)}
 local ok,answer=pcall(function()
  local by_tick=build.script({entry},0,proxy)
  return by_tick[0][1].call(build.session)
 end)
 if not ok or answer==nil or tostring(answer)=='0' then
  fleet.failed[pair]=true
  local why=ok and tostring(answer) or 'error'
  return 'fleet buy '..choice.macro..' yard='..yard.digits..' refused='..ctx.word(why)
 end
 fleet.bought[key]=(fleet.bought[key] or 0)+1
 local used=fleet.used[key] or {}
 fleet.used[key]=used
 used[#used+1]=pair
 return 'fleet buy '..choice.macro..' yard='..yard.digits..' price='..price..' task='..tostring(answer)..' kind='..key..
  ' bought='..fleet.bought[key]..'/'..need.amount
end

-- Where an object is: its sector (Lua ID and digits) and its position there (metres).
local function place_of(ctx,lua,id)
 local ok,sector=pcall(ctx.env.GetComponentData,lua,'sectorid')
 local position=try(ctx.C.GetObjectPositionInSector,id)
 if not ok or position==nil then
  return nil
 end
 return {sector=sector,digits=sector_digits(ctx,sector),x=tonumber(position.x) or 0,y=tonumber(position.y) or 0,
  z=tonumber(position.z) or 0}
end

-- Metres between two places of one sector (huge for two sectors or a place unknown).
local function distance(first,second)
 if not first or not second or first.digits~=second.digits then
  return math.huge
 end
 return math.sqrt((first.x-second.x)^2+(first.y-second.y)^2+(first.z-second.z)^2)
end

-- The interact menu's "Fly to" to the spot for one ship (Lua CreateOrder MoveWait, as the script op 'move').
local function order(ctx,fleet,ship,slot)
 local point=fleet.point
 local angle=slot*GOLDEN_ANGLE
 local radius=M.BOT_FLEET_SPREAD*math.sqrt(slot)
 local selectable=try(function()
  return ctx.C.IsOrderSelectableFor('MoveWait',ship.id)
 end)
 if selectable==false then
  return 'unselectable'
 end
 local destination={point.sector,{point.x+radius*math.cos(angle),point.y,point.z+radius*math.sin(angle)}}
 ctx.env.CreateOrder(ship.lua,'MoveWait',{destination=destination},false,false,false,nil,nil,nil,true)
 return 'ordered'
end

-- The briefing's interaction button ("Contact the client"), clicked.
local function click_button(ctx,button)
 ctx.C.MissionBriefingInteractButtonClicked(ctx.mid)
 return 'fleet handover button='..ctx.word(button)
end

-- The next way to the hand-over talk: the briefing's button, then the client's call answered, by turns.
local function next_handover_way(ctx,fleet,button)
 fleet.hand_wait=0
 fleet.hand_way=fleet.hand_way+1
 if fleet.hand_way%2==1 and button~='' then
  return click_button(ctx,button)
 end
 local gate=ctx.tools.gate
 local question=0
 if gate and gate.md_media_question then
  question=tonumber(gate.md_media_question()) or 0
 end
 if question~=0 then
  ctx.env.RaisePlayerInteractionEvent(question)
  return 'fleet handover answer id='..question
 end
 if button~='' then
  return click_button(ctx,button)
 end
 return 'fleet handover no_way'
end

-- The hand-over: the dialog's accept (the left choice of the left/right pair), else the next way to the talk.
local function handover(ctx,fleet,button)
 local env=ctx.env
 local accept,selectable=env.GetDialogOption(M.BOT_FLEET_ACCEPT_OPTION)
 local decline=env.GetDialogOption(M.BOT_FLEET_DECLINE_OPTION)
 if tostring(accept or '')~='' and selectable and tostring(decline or '')~='' then
  env.SelectDialogOption(M.BOT_FLEET_ACCEPT_OPTION)
  fleet.hand_wait=0
  return 'fleet transfer accept choice='..M.BOT_FLEET_ACCEPT_OPTION..' text='..ctx.word(accept)
 end
 fleet.hand_wait=fleet.hand_wait+1
 if fleet.hand_way>0 and fleet.hand_wait<M.BOT_TRY_READINGS then
  return 'fleet handover wait way='..fleet.hand_way
 end
 return next_handover_way(ctx,fleet,button)
end

-- One decelerate tap for a throttle tap the rule gave (one a reading, until none is left).
local function brake(ctx,why)
 ctx.tap(M.BOT_KEY_DECELERATE)
 ctx.state.fleet_taps=ctx.state.fleet_taps-1
 return 'fleet '..why..' brake taps='..ctx.state.fleet_taps
end

-- Out of the circle by the throttle keys (the player's own ship was counted as one of the fleet).
local function leave(ctx,fleet)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 local here=place_of(ctx,ctx.lua_id(ctx.ship),ctx.ship)
 if not fleet.point then
  fleet.point=here      -- counted before the bot took the spot: it is inside the circle, so here is the spot
 end
 local away=distance(here,fleet.point)
 local taps=ctx.state.fleet_taps
 if away<M.BOT_FLEET_LEAVE and taps<M.BOT_TAPS then
  ctx.tap(M.BOT_KEY_ACCELERATE)
  ctx.state.fleet_taps=taps+1
  return 'fleet leave taps='..ctx.state.fleet_taps
 end
 if away>=M.BOT_FLEET_LEAVE and taps>0 then
  return brake(ctx,'left')
 end
 return 'fleet leave hold taps='..taps
end

-- The ships bought so far for every need, and the first purchase still due: {ships, by_need, wanted, built, have_all,
-- due={index, need, choice}}.
local function survey(ctx,fleet)
 local result={ships={},by_need={},wanted=0,built=0,have_all=true,due=nil}
 for index,need in ipairs(fleet.needs) do
  local key=need_key(index,need)
  local own=bought_ships(ctx,index,need)
  result.by_need[index]=own
  for _,ship in ipairs(own) do
   result.ships[#result.ships+1]=ship
  end
  result.wanted=result.wanted+need.amount
  result.built=result.built+math.min(#own,need.amount)
  local lacking=need.amount-math.max(#own,fleet.bought[key] or 0)
  if lacking>0 then
   result.have_all=false
   local choice=candidates(ctx,need,fleet)[1]
   if choice and not result.due then
    result.due={index=index,need=need,choice=choice}
   elseif not choice then
    fleet.no_yard=need.name
   end
  end
 end
 return result
end

-- The spot: the guidance autopilot; arrived in the mission's sector (M.BOT_FLEET_ARRIVED readings), the ship's place.
-- Its action text while it is not there yet, nil once it is.
local function reach_point(ctx,fleet,counts)
 local flown=ctx.fly_guidance(ctx.text,false)
 local here=place_of(ctx,ctx.lua_id(ctx.ship),ctx.ship)
 if flown=='guidance arrived' and here and here.digits==ctx.target_id then
  fleet.arrived=fleet.arrived+1
 else
  fleet.arrived=0
 end
 if fleet.arrived<M.BOT_FLEET_ARRIVED then
  return 'fleet '..flown..' ships='..counts
 end
 fleet.point=here
 return nil
end

-- Orders for every bought ship away from the spot that has none yet or stands still; the count of ships there.
local function send_ships(ctx,fleet,ships)
 local parts={}
 local near=0
 for slot,ship in ipairs(ships) do
  local at=place_of(ctx,ship.lua,ship.id)
  if distance(at,fleet.point)<=M.BOT_FLEET_NEAR then
   near=near+1
  else
   local last=fleet.last_place[ship.digits]
   if last and distance(at,last)<M.BOT_FLEET_STUCK then
    fleet.still[ship.digits]=(fleet.still[ship.digits] or 0)+1
   else
    fleet.still[ship.digits]=0
   end
   fleet.last_place[ship.digits]=at
   local pilot=try(ctx.env.GetComponentData,ship.lua,'assignedpilot')
   if not pilot then
    parts[#parts+1]='no_pilot='..ship.digits
   elseif not fleet.ordered[ship.digits] or fleet.still[ship.digits]>=M.BOT_FLEET_ORDER_AGAIN then
    fleet.ordered[ship.digits]=(fleet.ordered[ship.digits] or 0)+1
    fleet.still[ship.digits]=0
    local again=''
    if fleet.ordered[ship.digits]>1 then
     again='#'..fleet.ordered[ship.digits]
    end
    parts[#parts+1]=order(ctx,fleet,ship,slot)..'='..ship.digits..again
   end
  end
 end
 return parts,near
end

-- One need's next try: the yards and hulls it bought (and the hulls standing at the spot for it) are marked, and the
-- best candidate left is the next purchase (under a new key, so under new names). nil when no candidate is left (the
-- marks are taken back), else that candidate.
local function next_try(ctx,fleet,index,need,ships)
 local key=need_key(index,need)
 local marked={}
 local rejected_before=need.rejected or {}
 local rejected={}
 for macro in pairs(rejected_before) do
  rejected[macro]=true
 end
 for _,pair in ipairs(fleet.used[key] or {}) do
  if not fleet.failed[pair] then
   fleet.failed[pair]=true
   marked[#marked+1]=pair
  end
  rejected[pair:match('/(.*)$')]=true
 end
 for _,ship in ipairs(ships) do
  rejected[ship.macro]=true
 end
 need.rejected=rejected
 local choice=candidates(ctx,need,fleet)[1]
 if not choice then
  for _,pair in ipairs(marked) do
   fleet.failed[pair]=nil
  end
  need.rejected=rejected_before
  return nil
 end
 need.try=(need.try or 1)+1
 return choice
end

-- All ships at the spot and the progress stands for M.BOT_FLEET_COUNT_READINGS readings: one need (by turns) tries its
-- next hull or yard. Its action text, or nil.
local function not_counted(ctx,fleet,found)
 if fleet.count_progress~=ctx.progress then
  fleet.count_progress=ctx.progress
  fleet.count_wait=0
 end
 fleet.count_wait=fleet.count_wait+1
 if fleet.count_wait<M.BOT_FLEET_COUNT_READINGS then
  return nil
 end
 fleet.count_wait=0
 local count=#fleet.needs
 for offset=0,count-1 do
  local index=(fleet.reject_next+offset)%count+1
  local need=fleet.needs[index]
  local old_key=need_key(index,need)
  local choice=next_try(ctx,fleet,index,need,found.by_need[index] or {})
  if choice then
   fleet.reject_next=index%count
   return 'fleet not_counted kind='..old_key..' next_hull='..choice.macro..' yard='..choice.yard.digits
  end
 end
 return 'fleet not_counted no_next_hull progress='..tostring(ctx.progress)
end

-- The wanted ships for this mission and objective step: kept while the step is the one they were read at, let go on
-- another step; read once for each step and objective text.
local function fleet_needs_of_step(ctx,fleet)
 local step=ctx.objective_step or 0
 if fleet.needs and fleet.step~=step then
  drop_needs(fleet)
 end
 if fleet.needs then
  return true
 end
 local kind=ctx.objective_type or ''
 if fleet.finished and not M.BOT_FLEET_STEP_OBJECTIVES[kind] then
  return false            -- a later step of a mission whose fleet step has ended: a deliver, disembark or await only
 end
 local key=tostring(step)..'|'..ctx.text
 if fleet.checked[key] then
  return false
 end
 fleet.checked[key]=true
 declare(ctx.C)
 local ship=ctx.lua_id(ctx.ship)
 ctx.state.fleet_owner=try(ctx.env.GetComponentData,ship,'owner') or 'player'
 ctx.state.fleet_own_sector=sector_digits(ctx,try(ctx.env.GetComponentData,ship,'sectorid'))
 fleet.needs=try(M.fleet_needs,ctx)
 if fleet.needs then
  fleet.step=step
 end
 return fleet.needs~=nil
end

-- Whether this reading is of a fleet mission's fleet step, or the rule's own throttle taps are left to brake after it.
local function is_fleet_mission(ctx)
 if not ctx.has_ship or type(ctx.state)~='table' or type(ctx.mission)~='table' then
  return false
 end
 local fleet=fleet_state(ctx)
 local step=ctx.objective_step or 0
 local own_step=fleet.needs~=nil and fleet.step==step
 fleet.brake_only=false
 if not own_step and ctx.state.fleet_taps>0 then
  fleet.brake_only=true   -- the step moved on (or the mission ended) while the ship still flies at the taps' speed
  return true
 end
 if ctx.kind~='place' or ctx.any(ctx.words,M.BOT_FIGHT_WORDS) then
  return false
 end
 local kind=ctx.objective_type or ''
 if kind~='' and not M.BOT_FLEET_OBJECTIVES[kind] then
  return false
 end
 return fleet_needs_of_step(ctx,fleet)
end

M.rule{name='fleet',order=97,
 when=is_fleet_mission,
 act=function(ctx)
  declare(ctx.C)
  local fleet=fleet_state(ctx)
  local C=ctx.C
  if fleet.brake_only then
   return brake(ctx,'step_over')
  end
  -- the player's own ship is one of the fleet at the spot (objective.disembark, its text the ship's name)
  local own_name=try(function()
   return text_of(C.GetComponentName(ctx.ship))
  end) or ''
  local disembark=ctx.objective_type=='disembark' or (own_name~='' and ctx.text==own_name)
  if not disembark and ctx.state.fleet_taps>0 then
   return brake(ctx,'out')    -- out of the count: the objective moved on, the own ship is not to fly on
  end
  -- the hand-over: the client waits for the call (objective.await) or the briefing shows its button
  local button=try(function()
   return text_of(C.GetMissionBriefingButton(ctx.mid))
  end) or ''
  if ctx.objective_type=='await' or button~='' then
   ctx.guns(false)
   return handover(ctx,fleet,button)
  end
  if disembark then
   return leave(ctx,fleet)
  end
  local found=survey(ctx,fleet)
  if found.due then
   return buy(ctx,fleet,found.due.index,found.due.need,found.due.choice)
  end
  local counts=found.built..'/'..found.wanted
  if fleet.no_yard then
   counts=counts..' no_yard='..ctx.word(fleet.no_yard)
  end
  if not fleet.point then
   local flying=reach_point(ctx,fleet,counts)
   if flying then
    return flying
   end
  end
  local parts,near=send_ships(ctx,fleet,found.ships)
  if #parts>0 then
   return 'fleet order '..table.concat(parts,' ')
  end
  if found.have_all and #found.ships>0 and near>=#found.ships then
   local stepped=not_counted(ctx,fleet,found)
   if stepped then
    return stepped
   end
  end
  return 'fleet wait ships='..counts..' near='..near
 end}
