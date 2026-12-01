-- The trade driver (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog item
-- 'trade', playbooks gm_GM_LargeSupply_1/2, gm_GM_SupplyFactory_1, the Secure Resources threads of the war
-- subscriptions, SCALEPLATE_PIRATES_Drug_Cartel, start_x4ep1_gamestart_pirate1): missions that are won by trading,
-- played the way a person trades. It reads which wares are wanted, gets them into the hold (bought where they are
-- sold, with the docked trade menu's calls; the BotGive cheat when nobody near sells them or buying went wrong),
-- carries them to a buyer and sells them there (or delivers them into the mission's own trade offers), trip after
-- trip until the objective is done.
--
-- Reader trade (order 20, after the objective reader at 10): ctx.trade_plan, nil when the mission is no trade:
--   {flavor=<below>, station=<digits: the one buyer or seller; nil for supply>,
--    jobs={{ware, left, kind, mission}, ...}}
--   (left: units still wanted, nil when nothing says; kind 'sell' into a buy offer or 'buy' from a sell offer;
--   mission: the offer is the mission's own). Read as a person reads the briefing, three flavors:
--   supply   an objective without a target object, of a hand-in mission (deliver, restock, trade) whose briefing steps
--            count wares the way X4 writes them, '<ware> (<delivered> / <total>)' (page 30004 id 1053; md
--            RML_LargeSupply): GM_LargeSupply and the Large Supply submissions of the war threads. Sold to any station
--            of the mission's faction in the sector the objective names ('... stations in: <sector>'; else the ship's
--            own), the nearest with a buy offer for the ware first (RML_LargeSupply counts any such sale).
--   restock  a station target of a hand-in mission whose steps name wares with the station's stock level, '<ware> NN%'
--            (md RML_SupplyFactory): GM_SupplyFactory and its submissions. The steps from the active one on are those
--            still short; each is sold into the station's own buy offer, as much as the offer takes. A station whose
--            offers X4 shows none of (one the player does not know yet: live 24 Nov, run 20261124-013922, the factory
--            of GM_SupplyFactory read 'Unknown Station' in an unknown sector, and no rule ever traded) gives every
--            such step's ware with no count (left nil, the row's '?' and trade_offers=unread): the steps list only
--            wares the station buys (RML_SupplyFactory's GenerateSupplyWareList), and the counts are read there.
--   offer    a station or ship target with the mission's own trade offers (ismissionoffer; md RML_Trade_Wares: the plot
--            deliveries, the pirate start's casino) for a ware the objective or a briefing step names: delivered into a
--            buy offer (objective deliver) or bought from a sell offer (objective buy). Docked with the wares,
--            RML_Trade_Wares turns the objective into a custom step without a target whose text is the ware: then the
--            docked container's offers.
-- Never taken: a barter (md GM_BarterWares: the objective or a step 'delivered / required x ware', or the barter
-- reader's ctx.barter_phase): its wares go by its own transfer, and a sale there is counted as the transfer whatever
-- moved (playbook gm_GM_BarterWares_1); a fight; items for the inventory (the hand-in rule's); a mission whose steps
-- name no ware.
-- It also publishes the plan's wares as ctx.trade_wares={{ware, amount=left or M.BOT_TRADE_LOAD, inventory=false}, ...}
-- (the bot's ware list shape), so that the cargo ship rule's need (M.ship_need, which reads every ctx.*_wares) sees
-- the volume a supply or restock wants. Its words in the row: trade=<flavor>:<ware>=<left>,... ; trade=no_ware_names
-- when X4 named no economy ware (asked again after M.BOT_TRADE_RESCAN readings).
--
-- Rule trade (order 70): it answers while the reader found a plan and there is work it can do (M.trade_has_work): a way
-- under way, a carried ware of the plan to sell, or a next job whose ware the hold takes (GetFreeCargoAfterTradeOrders
-- of at least 1, or unreadable). It stands aside, so that the readings reach the cargo ship rule (ship, 61, asked
-- before this one; the cargo_ship item), when the hold carries nothing of the plan's to sell and takes none of the
-- next ware; while that
-- rule's purchase is under way (ctx.state.ship_plan of this mission in a phase other than idle, done or failed); and,
-- with nothing to sell, while that rule (when it is loaded) has not been asked for this mission and M.ship_need says
-- the ship's storage is short for the wares. Why 70: a supply objective has no target, and the
-- guidance flight (place, 100) would press Shift+A to a guidance that is not there (live 23 Nov, GM_LargeSupply
-- "Deliver: Foodstuffs to our stations in: Sacred Relic": guidance_again for the whole drive); docked at a seller or
-- a buyer the ship must stay until the trade is done, before the docking rules' undock_place (82) and the built-in
-- undock (200), which leave any dock that is not the objective's target; before approach (300) and station (700),
-- which fly to the target only and sell once. The hunt (90) takes only fight missions, which this never takes; the
-- narrow reader keeps it off every other mission. One reading:
--   * a way under way (a trade, a gift, a payment) waits up to M.BOT_TRADE_WAIT readings for the hold or the wallet to
--     show it; one that showed nothing is counted and the next way is taken (feedback, as the deploy's tries);
--   * a wanted ware in the hold: to its buyer (out of another dock: the docked menu's Undock, then the autopilot,
--     which undocks too; the flight while far, below; the proven docking flight within X4's docking range,
--     ctx.start_docking with the DockKit cheat), docked there every carried wanted ware into the buyer's offers.
--     The flight while far: StartAutoPilot (the map's autopilot) to the station; the objective's own station in
--     another sector by the mission's guidance first (Shift+A, ToggleAutoPilot, with the mission made the active one:
--     X4's guidance leads there also through sectors the player does not know, RML_SupplyFactory's showunknownpath).
--     Live 24 Nov X4's autopilot took StartAutoPilot to a station of an unknown sector back at once (ap=0 and the same
--     position for ten minutes, GM_SupplyFactory and GM_Scan alike). An ask after which the autopilot is off and the
--     ship neither nearer nor in another sector is a miss; M.BOT_TRADE_FLY_MISSES of them take the next way (the
--     objective's station: guidance and autopilot in turn), and a station with no way left is given up for another.
--     A large supply's buyer is picked, not given: a sale that leaves the briefing's count where it was for
--     M.BOT_TRADE_COUNT_WAIT readings did not count (not_counted), and that buyer is left for the ware; no buyer known
--     while the ship is outside the mission's sector: the autopilot to the faction's first station there, to look
--     (far stations' offers may not show);
--   * none in the hold: a seller near the work (the ship's sector and the buyer's; not hostile; a sell offer that is no
--     mission's; for a large supply not a station that buys the ware too, nor the picked buyer: no buying back from
--     the station the ware is sold to) is flown to and bought from, the money first by the Wallet cheat when the
--     account is short; nobody
--     near sells it, or M.BOT_TRADE_BUY_FAILS purchases went wrong: the BotGive cheat. As much as the job still wants
--     and the hold takes (GetFreeCargoAfterTradeOrders): a hold that takes none is no work of this rule (see above;
--     the no_storage word is only said when the room is gone between the rule's when and its act). Bought are the
--     first M.BOT_TRADE_BUY_LOADS loads of the mission (the purchase is a person's way, and it is tested); the loads
--     after them come by the BotGive cheat where the ship is: a restock wants thousands of units of several wares,
--     and a flight to a seller and back for every hold of them does not fit the sweep's ten minutes a mission. The
--     job is the first whose ware the hold takes (a restock may list a ware of a storage the ship lacks);
--   * a buy job (the mission's sell offer): docked at its station, the purchase.
-- A buyer or seller whose trade went wrong M.BOT_TRADE_STRIKES times, or whose docking flights ended undocked
-- M.BOT_TRADE_FLIGHTS times, is left for the next one (the mission's own station is tried again after
-- M.BOT_TRADE_RESCAN readings; with no buyer left, a rest of as many readings, then the docking flights count anew).
-- The mission's own station (offer and restock plans) has no other: M.BOT_TRADE_STRIKES trades of a ware there that
-- showed nothing stop that ware's trades, and the rule answers the stop 'trade sale_refused <ware> buyer=<id>' (or
-- purchase_refused ... seller=<id>) instead of queueing them again: the expected stop when the one-argument
-- GetTradeList lists no playeronly mission offers and the trade capture refuses them (offer_unlisted). Docked there
-- with a carried ware it has no offer for (any more), that ware rests M.BOT_TRADE_RESCAN readings, so that the other
-- wares go on (the briefing drops a ware the station stops buying at its next check).
--
-- Calls (every one a person's, captured and replayed in this player's scope): AddTradeToShipQueue with immediate true
-- and SignalObject 'docked_player_trade_added' (the docked trade menu's Confirm; the trade family, X4LAN_UI_TRADE: the
-- offer travels as {station, ware, side, mission flag, place}), StartAutoPilot, ToggleAutoPilot (Shift+A) and
-- StopAutoPilot (the autopilot family), SetActiveMission (the mission list's call, the missions family),
-- UndockPlayerShip and the docking flight's RequestDockAt (the dock family), AddUITriggeredEvent for the BotGive,
-- Wallet and DockKit cheats (K.GLOBALS; MD cues of native_gate_ui_replay.xml). Reads only: GetMissionObjectiveStep3,
-- GetMissionIDDetails, GetActiveMissionID, IsAutoPilotActive, GetNumWares/GetWares, GetWareData, GetTradeList,
-- GetComponentData, GetContainedStations(ByOwner), GetClusters, GetSectors, GetContextByClass,
-- GetFreeCargoAfterTradeOrders, GetPlayerMoney, GetDistanceBetween. State:
-- ctx.state.trade_run (per mission), trade_names (the ware names, kept once a read gave some), trade_names_tried.
-- Read, not written: ctx.state.ship_plan (the cargo ship rule's), ctx.barter_phase (the barter reader's).
-- Multiplayer: RML_LargeSupply counts every sale whose seller isplayerowned (event_player_trade_completed): in coop one
-- player's sales count for the other's mission, in factions mode a slot 2+ ship may not read as player owned; the
-- stations' demand is shared, so one player's sales leave less to buy for the other.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'typedef struct { const char* text; const char* actiontext; const char* detailtext; int step; bool failed; bool completedoutofsequence; } MissionObjectiveStep3;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'MissionObjectiveStep3 GetMissionObjectiveStep3(uint64_t missionid, size_t objectiveIndex);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'uint64_t GetActiveMissionID(void);',
  'uint32_t GetNumWares(const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);',
  'uint32_t GetWares(const char** result, uint32_t resultlen, const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_TRADE_WAIT=5            -- readings a trade, a gift or a payment may take to show in the hold or the wallet
M.BOT_TRADE_COUNT_WAIT=3      -- readings a large supply's sale may take to show in the briefing's count
M.BOT_TRADE_UNDOCK_WAIT=4     -- readings an undock may take before the next way of leaving the dock
M.BOT_TRADE_FLIGHTS=2         -- docking flights at one station that ended undocked before it is left for another
M.BOT_TRADE_STRIKES=2         -- trades of a ware at one station that showed nothing before another station is tried
M.BOT_TRADE_GIVES=3           -- gifts of one ware that never showed in the hold before the gift is given up
M.BOT_TRADE_BUY=true          -- the wares are bought where they are sold first (a person's way), the gift after that
M.BOT_TRADE_BUY_FAILS=2       -- purchases of one ware that went wrong before the gift is its way
M.BOT_TRADE_BUY_LOADS=1       -- loads of a mission bought where they are sold; the loads after them are the gift
M.BOT_TRADE_FLY_MISSES=2      -- autopilot asks that left the ship where it was before the next way of flying there
M.BOT_TRADE_FLY_GAIN=1000     -- metres the distance must fall after an ask for the flight to count as begun
M.BOT_TRADE_CREDITS_SPARE=10000   -- credits the Wallet cheat raises beyond what a purchase lacks
M.BOT_TRADE_RESCAN=6          -- readings before a ware nobody buys, or a station given up, is tried again
M.BOT_TRADE_LOAD=100          -- units loaded when neither the job nor the hold says how many
M.BOT_TRADE_STEPS=20          -- briefing steps read at most
M.BOT_TRADE_FAR=1e15          -- metres a station in another sector counts for when the nearest is picked
M.BOT_TRADE_WARE_TAG='economy'    -- the wares X4's trade searches list (C.GetWares, as the map's trade search does)
-- What the objective's type asks of the mission's own trade offers: deliver into its buy offers, buy from its sell
-- offers; either for the custom transfer step and when X4 names no type. Other objective types never trade with them.
M.BOT_TRADE_OFFER_KINDS={deliver='sell',buy='buy',custom='any',['']='any'}
M.BOT_TRADE_TRANSFER_STEP='custom'    -- RML_Trade_Wares' step while docked with the wares (objective.custom, no target)
-- Text patterns (digits and signs only, no game text): a supply step's count '(<delivered> / <total>)', a station
-- supply step's stock level 'NN%', a barter step's 'delivered / required x ware'.
M.BOT_TRADE_COUNT='%((%d[%d,%.]*)%s*/%s*(%d[%d,%.]*)%)'
M.BOT_TRADE_PERCENT='(%d+)%%'
M.BOT_TRADE_BARTER='%d+%s*/%s*%d+%s+x%s'
local ESCAPE_CODE='\27.'      -- X4's colour codes in texts: ESC and one letter

-- ---------------------------------------------------------------------------------------------------------------------
-- Reading helpers (reads only).

local function list_or_empty(ok,value)
 if ok and type(value)=='table' then
  return value
 end
 return {}
end

local function text_of(pointer)
 if pointer==nil then
  return ''
 end
 return ffi.string(pointer)
end

-- A text as names are compared in it: without colour codes, in lower case.
local function folded(text)
 local cleaned=tostring(text or ''):gsub(ESCAPE_CODE,'')
 return cleaned:lower()
end

-- Whether any of these texts holds the (folded) name.
local function named_in(texts,name)
 for _,text in ipairs(texts) do
  if folded(text):find(name,1,true) then
   return true
  end
 end
 return false
end

-- An ID as a key for comparing: the digits of a component (a Lua ID, a 64-bit cdata, a number), else the text itself.
local function key_of(ctx,value)
 if value==nil then
  return nil
 end
 local kind=type(value)
 if kind=='cdata' or kind=='number' then
  return ctx.plain(value)
 end
 if kind=='string' then
  return value
 end
 local ok,converted=pcall(ctx.env.ConvertIDTo64Bit,value)
 if ok and converted~=nil then
  return ctx.plain(converted)
 end
 return tostring(value)
end

local function keys_of(ctx,list)
 local keys={}
 for _,value in ipairs(list) do
  keys[#keys+1]=key_of(ctx,value)
 end
 return keys
end

-- The sector a component (digits) is in, as X4 gives it (a Lua ID); nil when it cannot be read.
local function sector_id(ctx,digits)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(digits),'sectorid')
 if not ok then
  return nil
 end
 return sector
end

-- Metres from the player's ship to a component (digits); -1 in another sector or when it cannot be read.
local function distance_to(ctx,digits)
 local own=key_of(ctx,sector_id(ctx,ctx.plain(ctx.ship)))
 local there=key_of(ctx,sector_id(ctx,digits))
 if own==nil or there==nil or own~=there then
  return -1
 end
 local ok,distance=pcall(ctx.C.GetDistanceBetween,ctx.ship,ctx.u64(digits))
 if not ok then
  return -1
 end
 return tonumber(distance) or -1
end

-- The station or ship the player's ship is docked at (digits), as the docked menu reads it; nil when not docked.
local function docked_at(ctx)
 if not ctx.is_docked() then
  return nil
 end
 local ok,container=pcall(function()
  return ctx.C.GetContextByClass(ctx.ship,'container',false)
 end)
 if ok and container~=nil then
  local digits=ctx.plain(container)
  if digits~='0' then
   return digits
  end
 end
 -- the docking flight's own record, when X4 cannot be asked
 return ctx.state.docked_at
end

-- The player's hold: {ware=amount}, empty when it cannot be read.
local function hold_of(ctx)
 local hold={}
 local ok,cargo=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'cargo')
 if not ok or type(cargo)~='table' then
  return hold
 end
 for ware,amount in pairs(cargo) do
  hold[ware]=tonumber(amount) or 0
 end
 return hold
end

-- Units of a ware the hold still takes after its queued trades (the trade menu's limit), nil when it cannot be read.
local function free_for(ctx,ware)
 local ok,free=pcall(ctx.env.GetFreeCargoAfterTradeOrders,ctx.lua_id(ctx.ship),ware)
 if not ok then
  return nil
 end
 return tonumber(free)
end

-- The player's money in credits (the slot's own account in factions mode: the trade view answers), nil when unread.
local function money_of(ctx)
 local ok,money=pcall(ctx.env.GetPlayerMoney)
 if not ok then
  return nil
 end
 return tonumber(money)
end

local function hostile(ctx,digits)
 local ok,enemy=pcall(ctx.env.GetComponentData,ctx.lua_id(digits),'isenemy')
 return ok and enemy==true
end

-- A container's trade offers, as the core's trade capture finds them again (GetTradeList of the container alone).
local function offers_of(ctx,digits)
 local offers={}
 local ok,list=pcall(ctx.env.GetTradeList,ctx.lua_id(digits))
 if not ok or type(list)~='table' then
  return offers
 end
 for i=1,#list do
  offers[i]=list[i]
 end
 return offers
end

-- The units an offer still trades; math.huge when it does not say.
local function offer_units(offer)
 local amount=tonumber(offer.amount)
 if amount==nil then
  return math.huge
 end
 return amount
end

-- The first offer for the ware on that side ('isbuyoffer': the container buys; 'isselloffer'), the mission's own or
-- not as asked, with units left; nil when there is none.
local function find_offer(offers,ware,side,mission)
 for _,offer in ipairs(offers) do
  local own=offer.ismissionoffer and true or false
  if offer.ware==ware and offer[side] and own==mission and offer_units(offer)>0 then
   return offer
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the mission wants (the reader's half).

-- A ware as the texts write its name (folded); nil for an item of the inventory (the hand-in's) or an unknown ware.
local function ware_entry(ctx,ware)
 local ok,name=pcall(ctx.env.GetWareData,ware,'name')
 local read,transport=pcall(ctx.env.GetWareData,ware,'transport')
 if not ok or name==nil or not read or transport==nil or transport=='inventory' then
  return nil
 end
 local text=folded(name)
 if text=='' then
  return nil
 end
 return {ware=ware,name=text}
end

local function longest_first(first,second)
 if #first.name~=#second.name then
  return #first.name>#second.name
 end
 return first.name<second.name
end

-- The wares a briefing may name: X4's economy wares, longest name first (so that the longest name a text holds wins),
-- kept once read. A read that gave none (GetNumWares failed or answered 0) is not kept: it is asked again after
-- M.BOT_TRADE_RESCAN readings, and until then ctx.trade_names_missing says so (the reader's row word).
local function ware_names(ctx)
 local state=ctx.state
 if state.trade_names then
  return state.trade_names
 end
 local readings=tonumber(ctx.readings) or 0
 local tried=state.trade_names_tried
 if tried~=nil and readings-tried<M.BOT_TRADE_RESCAN then
  ctx.trade_names_missing=true
  return {}
 end
 local names={}
 local ok,count=pcall(function()
  return ctx.C.GetNumWares(M.BOT_TRADE_WARE_TAG,false,'','')
 end)
 count=ok and tonumber(count) or 0
 if count>0 then
  local buffer=ffi.new('const char*[?]',count)
  local read,filled=pcall(function()
   return ctx.C.GetWares(buffer,count,M.BOT_TRADE_WARE_TAG,false,'','')
  end)
  filled=read and math.min(tonumber(filled) or 0,count) or 0
  for i=0,filled-1 do
   local entry=ware_entry(ctx,ffi.string(buffer[i]))
   if entry then
    names[#names+1]=entry
   end
  end
 end
 table.sort(names,longest_first)
 if #names==0 then
  state.trade_names_tried=readings
  ctx.trade_names_missing=true
  return names
 end
 state.trade_names=names
 state.trade_names_tried=nil
 return names
end

-- The ware a text names (the longest name it holds), nil for none.
local function ware_named(names,text)
 local haystack=folded(text)
 for _,entry in ipairs(names) do
  if haystack:find(entry.name,1,true) then
   return entry.ware
  end
 end
 return nil
end

-- The mission's briefing steps {{index, text}, ...} as the briefing menu reads them, and the active step (0: unread).
local function briefing(ctx)
 local count=tonumber(ctx.objective_steps)
 local active=tonumber(ctx.objective_step)
 if count==nil or active==nil then
  local ok,details=pcall(function()
   return ctx.C.GetMissionIDDetails(ctx.mid)
  end)
  if ok and details~=nil then
   count=tonumber(details.numBriefingObjectives)
   active=tonumber(details.activeBriefingStep)
  end
 end
 local steps={}
 for index=1,math.min(count or 0,M.BOT_TRADE_STEPS) do
  local ok,step=pcall(function()
   return ctx.C.GetMissionObjectiveStep3(ctx.mid,index)
  end)
  if ok and step~=nil then
   steps[#steps+1]={index=index,text=text_of(step.text)}
  end
 end
 return steps,active or 0
end

-- Whether any of these texts (the objective's and the steps') is a barter's count 'delivered / required x ware'.
-- The objective's own text counts too: live 23 Nov a barter's objective read 'Deliver: 0 / 1501 x Hydrogen' with no
-- type words, and its steps may not be readable.
local function barter(texts)
 for _,text in ipairs(texts) do
  if tostring(text):find(M.BOT_TRADE_BARTER) then
   return true
  end
 end
 return false
end

-- The objective's text and every step's: where the wanted wares are named.
local function texts_of(ctx,steps)
 local texts={ctx.text or ''}
 for _,step in ipairs(steps) do
  texts[#texts+1]=step.text
 end
 return texts
end

local function number_of(text)
 local digits=text:gsub('[,%.]','')
 return tonumber(digits)
end

-- A supply step's count: delivered and total; nil when the text holds none.
local function count_of(text)
 local delivered,total=text:match(M.BOT_TRADE_COUNT)
 if delivered==nil then
  return nil
 end
 return number_of(delivered),number_of(total)
end

-- The jobs of the mission's own offers at a container: each offer of the mission whose ware the texts name, a sale
-- into its buy offer or a purchase from its sell offer, as the objective's type asks ('sell', 'buy' or 'any').
local function offer_jobs(ctx,offers,texts,wanted)
 local jobs={}
 local seen={}
 for _,offer in ipairs(offers) do
  local kind=nil
  if offer.isbuyoffer then
   kind='sell'
  elseif offer.isselloffer then
   kind='buy'
  end
  local fits=offer.ismissionoffer and kind~=nil and (wanted=='any' or wanted==kind)
  local entry=fits and not seen[offer.ware] and ware_entry(ctx,offer.ware)
  if entry and named_in(texts,entry.name) and offer_units(offer)>0 then
   seen[offer.ware]=true
   jobs[#jobs+1]={ware=offer.ware,left=tonumber(offer.amount),kind=kind,mission=true}
  end
 end
 return jobs
end

-- One restock step's job: its ware sold into the station's own buy offer (no mission's) as far as that offer takes;
-- with the station's offers unread, the ware with no count (left nil). nil when the step is none of the restock's.
local function restock_job(names,step,active,offers,unread)
 local level=step.text:match(M.BOT_TRADE_PERCENT)
 if level==nil or step.index<active then
  return nil
 end
 local ware=ware_named(names,step.text)
 if ware==nil then
  return nil
 end
 local offer=find_offer(offers,ware,'isbuyoffer',false)
 if offer==nil and not unread then
  return nil      -- the station buys it no more: RML_SupplyFactory drops the ware at its next check
 end
 local left=nil
 if offer then
  left=tonumber(offer.amount)
 end
 return {ware=ware,left=left,kind='sell',mission=false,level=tonumber(level)}
end

-- The jobs of a station's supply: the steps from the active one on that name a ware with its stock level. An empty
-- offer list is an unread one (X4 lists no offer of a station the player does not know): its second answer, true.
local function restock_jobs(ctx,steps,active,offers)
 local names=ware_names(ctx)
 local unread=#offers==0
 local jobs={}
 local seen={}
 for _,step in ipairs(steps) do
  local job=restock_job(names,step,active,offers,unread)
  if job and not seen[job.ware] then
   seen[job.ware]=true
   jobs[#jobs+1]=job
  end
 end
 return jobs,unread
end

-- The jobs of a large supply: every step that counts a ware short of its total.
local function supply_jobs(ctx,steps)
 local names=ware_names(ctx)
 local jobs={}
 local seen={}
 for _,step in ipairs(steps) do
  local delivered,total=count_of(step.text)
  local short=delivered~=nil and total~=nil and total>delivered
  local ware=short and ware_named(names,step.text)
  if ware and not seen[ware] then
   seen[ware]=true
   jobs[#jobs+1]={ware=ware,left=total-delivered,kind='sell',mission=false}
  end
 end
 return jobs
end

-- A plan for an objective with a target: the mission's own offers there, else a station's supply.
local function target_plan(ctx,steps,active,texts)
 if ctx.class~='station' and ctx.class~='ship' then
  return nil
 end
 local offers=offers_of(ctx,ctx.target_id)
 local wanted=M.BOT_TRADE_OFFER_KINDS[ctx.objective_type or '']
 if wanted then
  local jobs=offer_jobs(ctx,offers,texts,wanted)
  if #jobs>0 then
   return {flavor='offer',station=ctx.target_id,jobs=jobs}
  end
 end
 if ctx.class=='station' and ctx.any(ctx.words,M.BOT_HANDIN_WORDS) then
  local jobs,unread=restock_jobs(ctx,steps,active,offers)
  if #jobs>0 then
   return {flavor='restock',station=ctx.target_id,jobs=jobs,unread=unread}
  end
 end
 return nil
end

-- The sales of the docked container's mission offers for wares the hold carries (the custom transfer step;
-- RML_Trade_Wares shows it only to a ship docked there with the ware), and its purchases.
local function docked_offer_jobs(ctx,dock,texts,wanted)
 local hold=hold_of(ctx)
 local jobs={}
 for _,job in ipairs(offer_jobs(ctx,offers_of(ctx,dock),texts,wanted)) do
  if job.kind=='buy' or (hold[job.ware] or 0)>0 then
   jobs[#jobs+1]=job
  end
 end
 return jobs
end

-- A plan for an objective without a target object: RML_Trade_Wares' custom transfer step docked (the docked container's
-- mission offers; a large supply's deliver objective never trades with a mission's offers), else a large supply.
local function place_plan(ctx,steps,texts)
 local objective=ctx.objective_type or ''
 local dock=docked_at(ctx)
 if dock~=nil and objective==M.BOT_TRADE_TRANSFER_STEP then
  local jobs=docked_offer_jobs(ctx,dock,texts,M.BOT_TRADE_OFFER_KINDS[objective])
  if #jobs>0 then
   return {flavor='offer',station=dock,jobs=jobs}
  end
 end
 if ctx.any(ctx.words,M.BOT_HANDIN_WORDS) then
  local jobs=supply_jobs(ctx,steps)
  if #jobs>0 then
   return {flavor='supply',jobs=jobs}
  end
 end
 return nil
end

-- What the mission wants traded, or nil (see the head of this file).
function M.trade_plan(ctx)
 if not ctx.has_ship or ctx.kind=='none' or ctx.fight or ctx.any(ctx.words,M.BOT_FIGHT_WORDS) then
  return nil
 end
 -- the barter reader (order 20, by name before this one) found a barter: the barter rule's
 if ctx.barter_phase~=nil then
  return nil
 end
 local steps,active=briefing(ctx)
 local texts=texts_of(ctx,steps)
 if barter(texts) then
  return nil
 end
 if ctx.kind=='object' then
  return target_plan(ctx,steps,active,texts)
 end
 return place_plan(ctx,steps,texts)
end

-- The plan's wares as the bot's ware lists are written ({ware, amount, inventory}), for the readers and rules that read
-- every ctx.*_wares list (the cargo ship's M.ship_wares: a hold of the storage and the volume they need).
local function plan_wares(plan)
 local wares={}
 for _,job in ipairs(plan.jobs) do
  wares[#wares+1]={ware=job.ware,amount=job.left or M.BOT_TRADE_LOAD,inventory=false}
 end
 return wares
end

M.reader{name='trade',order=20,read=function(ctx)
 ctx.trade_plan=nil
 ctx.trade_wares=nil
 ctx.trade_names_missing=nil
 if not M.reading(ctx) then
  return
 end
 local plan=M.trade_plan(ctx)
 if plan==nil then
  if ctx.trade_names_missing then
   -- X4 named no economy ware: no supply or restock can be read (asked again after M.BOT_TRADE_RESCAN readings)
   ctx.row_extra[#ctx.row_extra+1]='trade=no_ware_names'
  end
  return
 end
 ctx.trade_plan=plan
 ctx.trade_wares=plan_wares(plan)
 local words={}
 for _,job in ipairs(plan.jobs) do
  words[#words+1]=job.ware..'='..tostring(job.left or '?')
 end
 ctx.row_extra[#ctx.row_extra+1]='trade='..plan.flavor..':'..table.concat(words,',')
 if plan.unread then
  -- the station shows no offers yet: the counts are read there
  ctx.row_extra[#ctx.row_extra+1]='trade_offers=unread'
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The trade (the rule's half): its state, the stations, the ways.

-- The bot's trade state for its mission (kept from reading to reading; a new mission starts a new one).
local function run_of(ctx)
 local state=ctx.state
 local run=state.trade_run
 if run==nil or run.mission~=ctx.mission.id then
  run={mission=ctx.mission.id,strikes={},flights={},gave_up={},gives={},buys={},way={},no_buyer={},refused={},
   undocks=0,bought=0}
  state.trade_run=run
 end
 return run
end

local function strike_key(station,ware)
 return station..'|'..ware
end

-- One more trade of the ware at the station that showed nothing (or at once the limit: the station has no offer).
local function strike(run,station,ware,all)
 local key=strike_key(station,ware)
 if all then
  run.strikes[key]=M.BOT_TRADE_STRIKES
  return
 end
 run.strikes[key]=(run.strikes[key] or 0)+1
end

-- Whether a station may still be used for a ware: not struck out for it, its docking flights not used up.
local function usable(run,station,ware)
 if (run.strikes[strike_key(station,ware)] or 0)>=M.BOT_TRADE_STRIKES then
  return false
 end
 return (run.flights[station] or 0)<M.BOT_TRADE_FLIGHTS
end

-- Whether the mission's own station (an offer or a restock plan has no other) let M.BOT_TRADE_STRIKES trades of the
-- ware show nothing: the bot stops queueing them there (the row's sale_refused or purchase_refused).
local function refused(run,plan,ware)
 if plan.station==nil then
  return false
 end
 return (run.refused[ware] or 0)>=M.BOT_TRADE_STRIKES
end

local function job_for(plan,ware)
 for _,job in ipairs(plan.jobs) do
  if job.ware==ware then
   return job
  end
 end
 return nil
end

-- The mission's faction (its client's: the owner of a large supply's buyers).
local function mission_faction(ctx)
 local faction=ctx.details and ctx.details[9]
 if type(faction)=='string' and faction~='' and faction~='nil' then
  return faction
 end
 local ok,details=pcall(function()
  return ctx.C.GetMissionIDDetails(ctx.mid)
 end)
 if ok and details~=nil then
  local text=text_of(details.faction)
  if text~='' then
   return text
  end
 end
 return nil
end

-- The known sectors by name, longest first: {{name, sector}, ...} (GetClusters, GetSectors), read once per mission.
local function sector_names(ctx,run)
 if run.sectors then
  return run.sectors
 end
 local list={}
 local ok,clusters=pcall(ctx.env.GetClusters,true)
 for _,cluster in ipairs(list_or_empty(ok,clusters)) do
  local read,sectors=pcall(ctx.env.GetSectors,cluster)
  for _,sector in ipairs(list_or_empty(read,sectors)) do
   local named,name=pcall(ctx.env.GetComponentData,sector,'name')
   if named and name~=nil and folded(name)~='' then
    list[#list+1]={name=folded(name),sector=sector}
   end
  end
 end
 table.sort(list,longest_first)
 run.sectors=list
 return list
end

-- The sector of a large supply: the one its objective names ('... stations in: <sector>'), else the ship's own.
local function supply_sector(ctx,run)
 local haystack=folded(ctx.text)
 for _,entry in ipairs(sector_names(ctx,run)) do
  if haystack:find(entry.name,1,true) then
   return entry.sector
  end
 end
 return sector_id(ctx,ctx.plain(ctx.ship))
end

-- Of these stations (digits), the nearest with an offer for the ware on that side (no mission's) that may still be
-- used; nil when there is none.
local function nearest_offer(ctx,run,stations,ware,side)
 local best=nil
 local best_distance=nil
 for _,station in ipairs(stations) do
  if usable(run,station,ware) and find_offer(offers_of(ctx,station),ware,side,false) then
   local distance=distance_to(ctx,station)
   if distance<0 then
    distance=M.BOT_TRADE_FAR
   end
   if best==nil or distance<best_distance then
    best=station
    best_distance=distance
   end
  end
 end
 return best
end

-- The buyer of a large supply's ware: a station of the mission's faction in the mission's sector that buys it, the
-- nearest first; the one picked is kept while it may still be used.
local function supply_buyer(ctx,run,job)
 local kept=run.buyer
 if kept and kept.ware==job.ware and usable(run,kept.station,job.ware) then
  return kept.station
 end
 run.buyer=nil
 local faction=mission_faction(ctx)
 if faction==nil then
  return nil
 end
 local sector=supply_sector(ctx,run)
 run.sector=sector
 local ok,stations=pcall(ctx.env.GetContainedStationsByOwner,faction,sector)
 local best=nearest_offer(ctx,run,keys_of(ctx,list_or_empty(ok,stations)),job.ware,'isbuyoffer')
 if best then
  run.buyer={station=best,ware=job.ware}
 end
 return best
end

-- The sectors a seller is looked for in: the ship's and the buyer's (the mission's station, or a large supply's
-- sector).
local function seller_sectors(ctx,run,plan)
 local sectors={}
 local own=sector_id(ctx,ctx.plain(ctx.ship))
 if own~=nil then
  sectors[#sectors+1]=own
 end
 local work=nil
 if plan.station then
  work=sector_id(ctx,plan.station)
 else
  if run.sector==nil then
   run.sector=supply_sector(ctx,run)
  end
  work=run.sector
 end
 if work~=nil then
  sectors[#sectors+1]=work
 end
 return sectors
end

-- The stations of those sectors (digits) a person could buy at: not hostile, not the buyer itself.
local function seller_stations(ctx,run,plan)
 local stations={}
 local seen={}
 for _,sector in ipairs(seller_sectors(ctx,run,plan)) do
  local sector_key='sector '..tostring(key_of(ctx,sector))
  if not seen[sector_key] then
   seen[sector_key]=true
   local ok,list=pcall(ctx.env.GetContainedStations,sector,true)
   for _,station in ipairs(keys_of(ctx,list_or_empty(ok,list))) do
    if not seen[station] and station~=plan.station and not hostile(ctx,station) then
     seen[station]=true
     stations[#stations+1]=station
    end
   end
  end
 end
 return stations
end

-- A large supply's sellers: not a station that buys the ware too (a trading station of the mission's faction may sell
-- and buy it: a person does not buy there and sell it back), never the buyer picked for it.
local function supply_sellers(ctx,run,stations,ware)
 local buyer=run.buyer and run.buyer.station
 local sellers={}
 for _,station in ipairs(stations) do
  local buys=find_offer(offers_of(ctx,station),ware,'isbuyoffer',false)
  if station~=buyer and buys==nil then
   sellers[#sellers+1]=station
  end
 end
 return sellers
end

local function choose_seller(ctx,run,plan,job)
 local kept=run.seller
 if kept and kept.ware==job.ware and usable(run,kept.station,job.ware) then
  return kept.station
 end
 run.seller=nil
 local stations=seller_stations(ctx,run,plan)
 if plan.station==nil then
  stations=supply_sellers(ctx,run,stations,job.ware)
 end
 local best=nearest_offer(ctx,run,stations,job.ware,'isselloffer')
 if best then
  run.seller={station=best,ware=job.ware}
 end
 return best
end

-- Out of a dock where the next station is not: the docked menu's Undock, and when the ship is still docked
-- M.BOT_TRADE_UNDOCK_WAIT readings later the autopilot to the next station (X4's autopilot undocks before it flies).
local function leave_dock(ctx,run,station,role)
 local last=run.undock_at
 if last~=nil and ctx.readings-last<M.BOT_TRADE_UNDOCK_WAIT then
  return 'trade undock wait '..role..'='..station
 end
 run.undock_at=ctx.readings
 run.undocks=run.undocks+1
 if run.undocks%2==1 then
  local answer=X4LAN_MISSION_BOT.undock(ctx)
  local said='nil'
  if answer~=nil then
   said=ffi.string(answer)
  end
  return 'trade undock '..said..' '..role..'='..station
 end
 run.follow=station
 ctx.state.follow=nil
 ctx.env.StartAutoPilot(ctx.lua_id(station))
 return 'trade undock autopilot '..role..'='..station
end

-- The ship's sector as a comparable key, nil when it cannot be read.
local function ship_sector(ctx)
 return key_of(ctx,sector_id(ctx,ctx.plain(ctx.ship)))
end

-- Whether the station is the objective's own target (a restock's factory, a delivery's station): its guidance leads
-- there.
local function objective_station(ctx,station)
 return ctx.kind=='object' and ctx.target_id==station
end

-- The ways of flying to a far station, the first first: the objective's own station in another sector by the
-- mission's guidance, then the autopilot; in its sector the autopilot, then the guidance; any other station by the
-- autopilot only.
local function fly_ways(ctx,station,distance)
 if not objective_station(ctx,station) then
  return {'autopilot'}
 end
 if distance<0 then
  return {'guidance','autopilot'}
 end
 return {'autopilot','guidance'}
end

-- The flight to this station (a new one for another station): its ways, the way taken now, its misses in a row and
-- what the last ask left (asked, the distance and the ship's sector then).
local function flight_to(ctx,run,station,distance)
 local flight=run.fly
 if flight==nil or flight.station~=station then
  flight={station=station,ways=fly_ways(ctx,station,distance),way=1,misses=0,asked=false,
   objective=objective_station(ctx,station)}
  run.fly=flight
 end
 return flight
end

-- Whether the last ask left the ship where it was: the same sector, and not nearer by M.BOT_TRADE_FLY_GAIN.
local function missed(ctx,flight,distance)
 if not flight.asked then
  return false
 end
 if ship_sector(ctx)~=flight.sector then
  return false
 end
 local nearer=distance>=0 and (flight.distance<0 or distance<flight.distance-M.BOT_TRADE_FLY_GAIN)
 return not nearer
end

-- An ask is made: where the ship is, for the next reading's check.
local function note_ask(ctx,run,flight,station,distance)
 flight.asked=true
 flight.distance=distance
 flight.sector=ship_sector(ctx)
 run.follow=station
 ctx.state.follow=nil      -- the approach rule's own flight is not this one
end

-- After M.BOT_TRADE_FLY_MISSES missed asks: the next way. The objective's own station has no other, so its ways come
-- round again; any other station with no way left is given up as one whose docking flights ran out (usable() is false
-- for it: another seller or buyer is picked). Returns the reading's words when the station was given up.
local function next_way(run,flight,station,role)
 flight.misses=0
 flight.way=flight.way+1
 if flight.way<=#flight.ways then
  return nil
 end
 if flight.objective then
  flight.way=1
  return nil
 end
 run.flights[station]=M.BOT_TRADE_FLIGHTS
 run.fly=nil
 run.follow=nil
 return 'trade fly_failed '..role..'='..station..' ways='..#flight.ways
end

-- Whether the bot's mission is the player's active one, whose guidance Shift+A flies (true when it cannot be read:
-- the bot made it the active one at its first reading).
local function mission_active(ctx)
 local ok,active=pcall(function()
  return ctx.C.GetActiveMissionID()
 end)
 if not ok or active==nil then
  return true
 end
 return ctx.plain(active)==ctx.mission.id
end

-- The mission's guidance to its objective's station: the mission made the active one first (once a flight), an
-- autopilot that flies elsewhere stopped (Shift+A is a toggle: it would only turn that one off), then Shift+A.
local function ask_guidance(ctx,run,flight,station,role,distance)
 if not flight.activated and not mission_active(ctx) then
  flight.activated=true
  flight.asked=false
  ctx.C.SetActiveMission(ctx.mid)
  return 'trade guidance_activate '..role..'='..station
 end
 if ctx.C.IsAutoPilotActive() then
  flight.asked=false
  run.follow=nil
  ctx.state.follow=nil
  ctx.env.StopAutoPilot()
  return 'trade guidance_stop '..role..'='..station
 end
 note_ask(ctx,run,flight,station,distance)
 ctx.C.ToggleAutoPilot(false)
 return 'trade guidance '..role..'='..station..' distance='..math.floor(distance)
end

-- The map's autopilot to the station (it takes a new target while it flies).
local function ask_autopilot(ctx,run,flight,station,role,distance)
 note_ask(ctx,run,flight,station,distance)
 ctx.env.StartAutoPilot(ctx.lua_id(station))
 return 'trade autopilot '..role..'='..station..' distance='..math.floor(distance)
end

-- Far from the station: the flight there, asked again whenever the autopilot is off (see the head of this file).
local function fly_to(ctx,run,station,role,distance)
 local flight=flight_to(ctx,run,station,distance)
 local way=flight.ways[flight.way]
 if ctx.C.IsAutoPilotActive() and run.follow==station then
  flight.asked=false
  flight.misses=0
  if way=='guidance' then
   return 'trade guidance_flying '..role..'='..station
  end
  return 'trade flying '..role..'='..station
 end
 if missed(ctx,flight,distance) then
  flight.misses=flight.misses+1
 else
  flight.misses=0
 end
 -- the misses in a row of the way asked last (the row's missed=; a way that changed names the one before)
 local misses=flight.misses
 if misses>=M.BOT_TRADE_FLY_MISSES then
  local failed=next_way(run,flight,station,role)
  if failed then
   return failed
  end
  way=flight.ways[flight.way]
 end
 local words
 if way=='guidance' then
  words=ask_guidance(ctx,run,flight,station,role,distance)
 else
  words=ask_autopilot(ctx,run,flight,station,role,distance)
 end
 if misses>0 then
  words=words..' missed='..misses
 end
 return words
end

-- Docking flights at the station ran out: given up (another station is picked) for M.BOT_TRADE_RESCAN readings, then
-- the flights count from the start again (the mission's own station has no other).
local function given_up(ctx,run,station,role)
 local since=run.gave_up[station]
 if since==nil then
  run.gave_up[station]=ctx.readings
  since=ctx.readings
 end
 if ctx.readings-since<M.BOT_TRADE_RESCAN then
  return 'trade dock_failed '..role..'='..station..' flights='..run.flights[station]
 end
 run.gave_up[station]=nil
 run.flights[station]=0
 return nil
end

-- One step towards being docked at a station: out of another dock first, the autopilot while it is far (another
-- sector, or beyond X4's docking range), the docking flight within range.
local function travel(ctx,run,station,role)
 local dock=docked_at(ctx)
 if dock~=nil and dock~=station then
  return leave_dock(ctx,run,station,role)
 end
 run.undock_at=nil
 run.undocks=0
 local distance=distance_to(ctx,station)
 if distance<0 or distance>M.BOT_DOCK_RANGE then
  return fly_to(ctx,run,station,role,distance)
 end
 run.follow=nil
 run.fly=nil          -- arrived: the next flight starts with its first way
 if (run.flights[station] or 0)>=M.BOT_TRADE_FLIGHTS then
  local waiting=given_up(ctx,run,station,role)
  if waiting then
   return waiting
  end
 end
 local flights=(run.flights[station] or 0)+1
 run.flights[station]=flights
 return 'trade dock '..role..'='..station..' flight='..flights..' '..ctx.start_docking(station)
end

-- The pending way: what it was, the ware and what the hold (or the wallet) held before it.
local function expect(ctx,run,what,ware,before,station,job)
 run.pending={what=what,ware=ware,before=before,station=station,left=job and job.left,at=ctx.readings}
end

-- Docked at the buyer: every wanted ware the hold carries into the station's offers, as the docked trade menu's Confirm
-- queues them (AddTradeToShipQueue at once for each, then the menu's one signal).
local function sell_here(ctx,run,plan,station,hold)
 local offers=offers_of(ctx,station)
 local parts={}
 local first=nil
 for _,job in ipairs(plan.jobs) do
  local carried=hold[job.ware] or 0
  -- a picked buyer whose sales of the ware went wrong is left for the next one; the mission's own station has no other,
  -- and after its refusals the ware is not queued there again
  local struck=(plan.station==nil and not usable(run,station,job.ware)) or refused(run,plan,job.ware)
  local offer=nil
  if job.kind=='sell' and carried>0 and not struck then
   offer=find_offer(offers,job.ware,'isbuyoffer',job.mission)
  end
  if offer then
   local units=math.min(carried,offer_units(offer),job.left or carried)
   ctx.env.AddTradeToShipQueue(offer.id,ctx.ship,units,true)
   parts[#parts+1]='sell '..job.ware..'='..units..' offer='..tostring(offer.id)
   first=first or job
  end
 end
 if first==nil then
  -- nothing the hold carries is bought here (any more): the next buyer. The mission's own station has no other: the
  -- carried wares rest, so that the other wares go on
  for _,job in ipairs(plan.jobs) do
   if (hold[job.ware] or 0)>0 then
    strike(run,station,job.ware,true)
    if plan.station~=nil then
     run.no_buyer[job.ware]=ctx.readings
    end
   end
  end
  run.buyer=nil
  return 'trade no_offer buyer='..station
 end
 ctx.env.SignalObject(ctx.C.GetPlayerID(),'docked_player_trade_added',ctx.lua_id(ctx.ship))
 expect(ctx,run,'sell',first.ware,hold[first.ware] or 0,station,first)
 return 'trade '..table.concat(parts,' ')..' buyer='..station
end

-- Docked at a seller: the purchase as the docked trade menu makes it, the money first by the Wallet cheat when the
-- account is short (once per purchase that went wrong: then with what there is).
local function buy_here(ctx,run,station,job,amount,hold)
 local offer=find_offer(offers_of(ctx,station),job.ware,'isselloffer',job.mission)
 if offer==nil then
  strike(run,station,job.ware,true)
  run.seller=nil
  return 'trade sold_out '..job.ware..' seller='..station
 end
 local units=math.min(amount,offer_units(offer))
 local cost=(tonumber(offer.price) or 0)*units
 local money=money_of(ctx)
 if money~=nil and cost>money and not run.unpaid then
  local credits=math.ceil(cost-money)+M.BOT_TRADE_CREDITS_SPARE
  ctx.cheat('Wallet',{credits=credits})
  expect(ctx,run,'wallet',job.ware,money,station,job)
  return 'trade wallet credits='..credits..' for '..job.ware..'='..units
 end
 ctx.env.AddTradeToShipQueue(offer.id,ctx.ship,units,true)
 ctx.env.SignalObject(ctx.C.GetPlayerID(),'docked_player_trade_added',ctx.lua_id(ctx.ship))
 expect(ctx,run,'buy',job.ware,hold[job.ware] or 0,station,job)
 return 'trade buy '..job.ware..'='..units..' offer='..tostring(offer.id)..' seller='..station
end

-- The BotGive cheat: the ware into the hold (MD add_cargo, applied on every client in this player's scope).
local function give(ctx,run,job,amount,hold)
 local gives=run.gives[job.ware] or 0
 if gives>=M.BOT_TRADE_GIVES then
  return 'trade give_failed '..job.ware..' gives='..gives
 end
 ctx.cheat('BotGive',{ship=ctx.lua_id(ctx.ship),ware=job.ware,amount=amount,inventory=false})
 expect(ctx,run,'give',job.ware,hold[job.ware] or 0,nil,job)
 return 'trade give '..job.ware..'='..amount
end

-- How much one load takes: what the job still wants (M.BOT_TRADE_LOAD when it does not say), at most what the hold
-- takes.
local function load_amount(job,free)
 local amount=job.left or M.BOT_TRADE_LOAD
 if free~=nil then
  amount=math.min(amount,free)
 end
 return math.floor(amount)
end

-- The way of loading a ware: the one the mission settled on for it; else bought where it is sold while the mission
-- has bought fewer than M.BOT_TRADE_BUY_LOADS loads; else the gift.
local function load_way(run,ware)
 local way=run.way[ware]
 if way~=nil then
  return way
 end
 local bought=run.bought or 0
 if M.BOT_TRADE_BUY and bought<M.BOT_TRADE_BUY_LOADS then
  return 'buy'
 end
 return 'give'
end

-- Nothing of the ware in the hold: bought where it is sold, or the gift.
local function load_job(ctx,run,plan,job,hold)
 local amount=load_amount(job,free_for(ctx,job.ware))
 if amount<1 then
  return 'trade no_storage '..job.ware
 end
 local way=load_way(run,job.ware)
 if way=='buy' then
  local seller=choose_seller(ctx,run,plan,job)
  if seller and docked_at(ctx)==seller then
   return buy_here(ctx,run,seller,{ware=job.ware,left=job.left,mission=false},amount,hold)
  end
  if seller then
   return travel(ctx,run,seller,'seller')
  end
  run.way[job.ware]='give'    -- nobody near sells it
 end
 return give(ctx,run,job,amount,hold)
end

-- Nobody known to buy a large supply's ware: a person flies to the mission's sector and looks there (a station's offers
-- show near it): out of a dock, then the autopilot to the faction's first station there that is not given up (its
-- docking flights or its flights ran out). In that sector already, or nothing to fly to: nil (nobody buys it now).
local function look_for_buyer(ctx,run)
 local faction=mission_faction(ctx)
 local sector=run.sector
 if faction==nil or sector==nil then
  return nil
 end
 local own=key_of(ctx,sector_id(ctx,ctx.plain(ctx.ship)))
 if own~=nil and own==key_of(ctx,sector) then
  return nil
 end
 local ok,stations=pcall(ctx.env.GetContainedStationsByOwner,faction,sector)
 local first=nil
 for _,station in ipairs(keys_of(ctx,list_or_empty(ok,stations))) do
  -- a station whose flights ran out (or that no way of flying reached) is not flown to again before the rest
  if (run.flights[station] or 0)<M.BOT_TRADE_FLIGHTS then
   first=station
   break
  end
 end
 if first==nil then
  return nil
 end
 if docked_at(ctx)~=nil then
  return leave_dock(ctx,run,first,'look')
 end
 return fly_to(ctx,run,first,'look',distance_to(ctx,first))
end

-- A wanted ware in the hold: to its buyer, and sold there.
local function sell_job(ctx,run,plan,job,hold)
 local buyer=plan.station
 if buyer==nil then
  buyer=supply_buyer(ctx,run,job)
 end
 if buyer==nil and plan.station==nil then
  local looking=look_for_buyer(ctx,run)
  if looking then
   return looking
  end
 end
 if buyer==nil then
  -- a rest of M.BOT_TRADE_RESCAN readings; after it the stations whose docking flights ran out are tried again
  run.no_buyer[job.ware]=ctx.readings
  run.flights={}
  return 'trade no_buyer '..job.ware
 end
 if docked_at(ctx)==buyer then
  return sell_here(ctx,run,plan,buyer,hold)
 end
 return travel(ctx,run,buyer,'buyer')
end

-- The mission's own sell offer: docked at its station, the purchase.
local function buy_job(ctx,run,plan,job,hold)
 local station=plan.station
 if docked_at(ctx)~=station then
  return travel(ctx,run,station,'seller')
 end
 local amount=load_amount(job,free_for(ctx,job.ware))
 if amount<1 then
  return 'trade no_storage '..job.ware
 end
 return buy_here(ctx,run,station,job,amount,hold)
end

-- Whether the pending way showed: the hold grew (a gift, a purchase) or shrank (a sale), the wallet grew (a payment),
-- or the job's count moved.
local function showed(ctx,pending,plan,hold)
 if pending.what=='wallet' then
  local money=money_of(ctx)
  return money~=nil and money>pending.before
 end
 local now=hold[pending.ware] or 0
 if pending.what=='sell' and now<pending.before then
  return true
 end
 if pending.what~='sell' and now>pending.before then
  return true
 end
 local job=job_for(plan,pending.ware)
 return job==nil or job.left~=pending.left
end

-- A way that showed nothing in its time: counted, so that this reading takes the next way. A trade with the mission's
-- own station is counted for the ware too (refused): it has no other station to go to.
local function failed_way(run,plan,pending)
 local ware=pending.ware
 local trade=pending.what=='sell' or pending.what=='buy'
 if trade and plan.station~=nil and pending.station==plan.station then
  run.refused[ware]=(run.refused[ware] or 0)+1
 end
 if pending.what=='give' then
  run.gives[ware]=(run.gives[ware] or 0)+1
 elseif pending.what=='buy' then
  strike(run,pending.station,ware)
  run.seller=nil
  run.buys[ware]=(run.buys[ware] or 0)+1
  if run.buys[ware]>=M.BOT_TRADE_BUY_FAILS then
   run.way[ware]='give'
  end
 elseif pending.what=='sell' then
  strike(run,pending.station,ware)
  run.buyer=nil
 elseif pending.what=='wallet' then
  run.unpaid=true
 end
end

-- A way under way: its wait, or nil when there is none (it showed, or its time ran out: then counted as failed).
local function pending_wait(ctx,run,plan,hold)
 local pending=run.pending
 if pending==nil then
  return nil
 end
 if showed(ctx,pending,plan,hold) then
  run.pending=nil
  if pending.what=='give' then
   run.gives[pending.ware]=0
  elseif pending.what=='buy' then
   run.buys[pending.ware]=0
   run.refused[pending.ware]=0
   run.bought=(run.bought or 0)+1
  elseif pending.what=='sell' then
   run.refused[pending.ware]=0
  end
  local job=job_for(plan,pending.ware)
  if pending.what=='sell' and plan.station==nil and job~=nil and job.left==pending.left then
   -- a large supply's buyer is picked, not given: its sale must still show in the briefing's count
   run.verify={ware=pending.ware,left=pending.left,station=pending.station,at=ctx.readings}
  end
  return nil
 end
 if ctx.readings-pending.at<M.BOT_TRADE_WAIT then
  return 'trade wait '..pending.what..' '..pending.ware
 end
 run.pending=nil
 failed_way(run,plan,pending)
 return nil
end

-- A large supply's sale that left the briefing's count where it was for M.BOT_TRADE_COUNT_WAIT readings did not count
-- (a buyer of another faction or sector: the sector guessed when the objective named none): that buyer is left for
-- the ware. Until then the bot waits for the count; the reading's words, or nil when there is nothing to check.
local function verify_sale(ctx,run,plan)
 local check=run.verify
 if check==nil then
  return nil
 end
 local job=job_for(plan,check.ware)
 if job==nil or job.left~=check.left then
  run.verify=nil
  return nil
 end
 if ctx.readings-check.at<M.BOT_TRADE_COUNT_WAIT then
  return 'trade wait count '..check.ware
 end
 run.verify=nil
 strike(run,check.station,check.ware,true)
 run.buyer=nil
 return 'trade not_counted '..check.ware..' buyer='..check.station
end

-- Whether nobody bought this ware a moment ago (it is looked for again after M.BOT_TRADE_RESCAN readings).
local function resting(ctx,run,ware)
 local since=run.no_buyer[ware]
 return since~=nil and ctx.readings-since<M.BOT_TRADE_RESCAN
end

-- Whether a job may be worked on now: nobody-buys rest over, not refused by the mission's own station.
local function open_job(ctx,run,plan,job)
 return not resting(ctx,run,job.ware) and not refused(run,plan,job.ware)
end

-- Whether the hold takes some of the ware (its room after the queued trades; unreadable counts as room).
local function room_for(ctx,ware)
 local free=free_for(ctx,ware)
 return free==nil or free>=1
end

-- The job to work on: first a sale of a ware the hold carries, then the first job with something left whose ware the
-- hold takes (a restock may list a ware of a storage the ship lacks: the others go first), else the first job left
-- (none the hold takes: no work of this rule, see M.trade_has_work).
local function choose_job(ctx,run,plan,hold)
 for _,job in ipairs(plan.jobs) do
  if job.kind=='sell' and (hold[job.ware] or 0)>0 and open_job(ctx,run,plan,job) then
   return job
  end
 end
 local first=nil
 for _,job in ipairs(plan.jobs) do
  local wanted=job.left==nil or job.left>0
  if wanted and open_job(ctx,run,plan,job) then
   if room_for(ctx,job.ware) then
    return job
   end
   first=first or job
  end
 end
 return first
end

-- The stop word of a plan whose mission station refused a ware's trades (nil when none did): the live run reads it as
-- the case of mission offers the trade capture cannot find (see the head of this file).
local function refused_word(run,plan)
 for _,job in ipairs(plan.jobs) do
  if refused(run,plan,job.ware) then
   if job.kind=='buy' then
    return 'trade purchase_refused '..job.ware..' seller='..plan.station..' tries='..run.refused[job.ware]
   end
   return 'trade sale_refused '..job.ware..' buyer='..plan.station..' tries='..run.refused[job.ware]
  end
 end
 return nil
end

function M.trade_act(ctx)
 local plan=ctx.trade_plan
 local run=run_of(ctx)
 ctx.guns(false)
 -- docked: the flights that brought the ship here count no more against this station
 local dock=docked_at(ctx)
 if dock~=nil then
  run.flights[dock]=0
  run.gave_up[dock]=nil
 end
 local hold=hold_of(ctx)
 local waiting=pending_wait(ctx,run,plan,hold)
 if waiting then
  return waiting
 end
 local uncounted=verify_sale(ctx,run,plan)
 if uncounted then
  return uncounted
 end
 local job=choose_job(ctx,run,plan,hold)
 if job==nil then
  return refused_word(run,plan) or 'trade '..plan.flavor..' no_buyer wait'
 end
 if job.kind=='buy' then
  return buy_job(ctx,run,plan,job,hold)
 end
 if (hold[job.ware] or 0)>0 then
  return sell_job(ctx,run,plan,job,hold)
 end
 return load_job(ctx,run,plan,job,hold)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- When the rule answers: only while it can do work, so that the cargo ship's rule (ship, 61) gets the readings of a
-- ship whose hold is too small or has no storage for the wares.

-- The cargo ship rule's phases in which no purchase of a ship is under way.
M.BOT_TRADE_SHIP_RESTING={idle=true,done=true,failed=true}

-- The cargo ship rule's plan for this mission (ctx.state.ship_plan, tools/dev/native_gate_bot_ship.lua), nil when it
-- has none.
local function ship_plan_of(ctx)
 local plan=ctx.state.ship_plan
 if type(plan)~='table' or plan.mission~=ctx.mission.id then
  return nil
 end
 return plan
end

-- Whether the cargo ship rule is buying or boarding a ship for this mission: then its readings are its own.
local function ship_under_way(ctx)
 local plan=ship_plan_of(ctx)
 return plan~=nil and not M.BOT_TRADE_SHIP_RESTING[plan.phase]
end

-- Whether the cargo ship rule, when loaded and not yet asked for this mission, would buy a ship for its wares
-- (M.ship_need reads ctx.trade_wares with every other ware list).
local function ship_wanted(ctx)
 if type(M.ship_need)~='function' then
  return false
 end
 local plan=ship_plan_of(ctx)
 if plan~=nil and plan.phase~='idle' then
  return false
 end
 local ok,need=pcall(M.ship_need,ctx)
 return ok and need~=nil
end

-- Whether the rule has work this reading: a way under way to check, a carried ware to sell, a job left whose ware the
-- hold takes (or whose room cannot be read), or a stop to say (every job resting or refused). A hold that takes none
-- of the next ware, with nothing of the plan's to sell, is left to the other rules, and so is an empty hold of a
-- mission the cargo ship rule would buy a bigger ship for.
function M.trade_has_work(ctx)
 local plan=ctx.trade_plan
 if plan==nil or ctx.barter_phase~=nil then
  return false
 end
 if ship_under_way(ctx) then
  return false
 end
 local run=run_of(ctx)
 if run.pending~=nil or run.verify~=nil then
  return true
 end
 local hold=hold_of(ctx)
 local job=choose_job(ctx,run,plan,hold)
 if job==nil then
  return true
 end
 if job.kind=='sell' and (hold[job.ware] or 0)>0 then
  return true
 end
 if ship_wanted(ctx) then
  return false
 end
 local free=free_for(ctx,job.ware)
 return free==nil or free>=1
end

M.rule{name='trade',order=70,
 when=function(ctx)
  return M.trade_has_work(ctx)
 end,
 act=function(ctx)
  return M.trade_act(ctx)
 end}
