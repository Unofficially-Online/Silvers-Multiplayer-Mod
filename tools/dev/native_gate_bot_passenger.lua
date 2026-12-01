-- Passengers (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; rule order 94: after the
-- hunt, which takes only fight missions, and claim's suit trip (93); before the hand-in (95: this rule ends its own
-- talk first when the objective turns into a delivery), the hold (98: this rule's waits come with its talks and its
-- ship menu), the guidance flight, the undock rule and the approach, which each did the wrong thing here). GM_Transport_Passengers (type generic/transport; variants 2 and 3, and the war guild's passenger transports,
-- which run the same script) and the specialist of GMC_Improve_Station_Defences (generic/deliver, known by its name): a
-- person takes a passenger from where they wait to where they go.
-- Live, 23 Nov (run 20261123-191505): variant 2's "Pickup:" target was the NPC in a station 4.6 km away and the
-- autopilot to it stood still for two minutes; variant 3 talked to the NPC from 1.3 km by comm, found no hand-in choice,
-- cancelled, and only flew after the destination ship ('near' at 1.5 km, never docked).
-- What a person does, and the bot does the same (every world-changing call one the UI replay captures):
--  1 dock at the passenger's container (the station or the capital ship the NPC is in: GetContextByClass, read only):
--    far away (another sector, or beyond M.BOT_DOCK_RANGE) the autopilot to it first, then the bot's docking flight
--    (ctx.start_docking: the autopilot, RequestDockAt, X4's docking computer by DockKit); docked somewhere else first:
--    UndockPlayerShip
--  2 docked there: talk to them (StartConversationFromMenu 'default', the call of the stock comm list and of the
--    interact menu's Talk); the talk's "come on board" choice (SelectDialogOption: the stock texts of the passenger
--    scripts, or for a transport mission's pickup the only choice that is neither Goodbye nor "Deliver...")
--  3 the MD opens the stock "Choose Ship" menu (PlatformUndockMenu, mode movepassenger): the own ship's row as a click
--    picks it (the menu's own onRowChanged, then its onSelectElement, which closes it with ProceedFromMenu: captured)
--  4 the objective says wait (or embark on the own ship), or the person is aboard the own ship: hold still, docked; no
--    autopilot, no undock
--  5 dock at the destination: a ship (dockat on a ship: the docking flight takes any container); a station is left to
--    the built-in station rule
-- Only the objective types of a pickup (pickup_person, talkto, or none read) make the rule take a person: a later
-- objective on the same person (GMC's deliver: the hand-in of the items) is the built-in npc rule's.
-- Missions not known to carry passengers: the rule starts no talk of its own. It answers only a talk the built-in npc
-- rule started with the objective's person, and only when one of the stock "come on board" texts is shown; from then on
-- the mission is known, and the rule docks first and talks itself.
-- Feedback (the progress of these missions stays 0/0; the objective's step is the feedback): a talk that shows no
-- "come on board" after M.BOT_TRY_READINGS readings is cancelled and started again, at most M.BOT_PASSENGER_TALKS such
-- talks per person before the rule stands aside; a docking flight that ended undocked is flown again, at most
-- M.BOT_PASSENGER_DOCKS_MAX flights per container; a ship menu that stays on screen after the pick (the own ship not
-- listed or not of an allowed size) is closed (Helper.closeMenu: the conversation's cancel, captured) and the talk taken
-- again, at most M.BOT_PASSENGER_MENUS times.
-- Next to other rules: the hold (98) answers the waits of other missions; this rule answers a passenger mission's
-- waits itself, before it, because a ship menu or a talk can come during them. bot/dock (dock 250, undock 200/82)
-- docks at a person's container too; this rule answers first for passenger missions only and, like bot/dock, never
-- docks at the own ship nor at a ship too small to dock at.
-- Reader passenger (order 20): ctx.passenger_wait, the objective is a known passenger mission's wait (its type wait or
-- embark, the stock wait text when no type is read, or the own ship as the target): the dock rules keep the ship docked
-- through it (M.dock_here), also where the mission began docked.
-- Multiplayer: the bot acts only on a talk it or the built-in npc rule started and only on a ship menu that followed its
-- own choice, so a menu or a dialog of another player's mission on this client's screen is left alone; the pick is the
-- own ship (GetPlayerOccupiedShipID), never another player's ship of the shared whitelist.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_PASSENGER_TALKS=3          -- talks without the choice to one person before the rule stands aside
M.BOT_PASSENGER_MENUS=2          -- ship menus that stayed on screen after the pick before the bot only holds
M.BOT_PASSENGER_UNDOCK_AGAIN=3   -- readings still docked after an undock before it is asked again
M.BOT_PASSENGER_CHOICES_MAX=4    -- "come on board" choices without the ship menu before the bot only holds
M.BOT_PASSENGER_DOCKS_MAX=4      -- docking flights to one container that ended undocked before the bot gives up

-- The stock "come on board" choice texts: {page, id}.
--  gm_transport_passengers.xml $TextTable.$comeonboard = TextOffset+3: page 30101 for the variant offsets 100..3200,
--  and the war guild's passenger transports (x4ep1_war_subscriptions.xml: pages 30210..30216, offset 104000); the
--  pirate guild's (30207, offset 102000) is listed too, though its stock script is unfinished and never starts
--  gmc_improve_station_defences.xml $transport_comeonboard = 1000+111 of page 30230; gmc_assisted_task.xml 301 of 30231
M.BOT_PASSENGER_CHOICES={{30230,1111},{30231,301},{30207,102003}}
local TRANSPORT_PAGE=30101
local TRANSPORT_FIRST_OFFSET=100
local TRANSPORT_LAST_OFFSET=3200
local TRANSPORT_OFFSET_STEP=100
local COME_ON_BOARD=3            -- the come-on-board text's place after the variant's offset
for offset=TRANSPORT_FIRST_OFFSET,TRANSPORT_LAST_OFFSET,TRANSPORT_OFFSET_STEP do
 M.BOT_PASSENGER_CHOICES[#M.BOT_PASSENGER_CHOICES+1]={TRANSPORT_PAGE,offset+COME_ON_BOARD}
end
local WAR_GUILD_FIRST_PAGE=30210
local WAR_GUILD_LAST_PAGE=30216
local WAR_GUILD_OFFSET=104000
for page=WAR_GUILD_FIRST_PAGE,WAR_GUILD_LAST_PAGE do
 M.BOT_PASSENGER_CHOICES[#M.BOT_PASSENGER_CHOICES+1]={page,WAR_GUILD_OFFSET+COME_ON_BOARD}
end
M.BOT_PASSENGER_GOODBYE={1002,2}
M.BOT_PASSENGER_DELIVER={30135,120}   -- the stock "Deliver..." list of a hand-in: never the come-on-board choice
-- The names of missions that pick a passenger up without the transport type word (gmc_improve_station_defences.xml:
-- TextOffset 1000, the name is TextOffset+1 of page 30230)
M.BOT_PASSENGER_MISSION_NAMES={{30230,1001}}
-- The wait objective's texts (page 30004: 5104/5105 rml_transport_passengers_v2, 5106/5107 gm_transport_passengers),
-- for a reading whose objective type is not known
M.BOT_PASSENGER_WAIT_TEXTS={{30004,5104},{30004,5105},{30004,5106},{30004,5107}}
-- Objective types (GetActiveObjectiveType) that only passenger missions set
M.BOT_PASSENGER_OBJECTIVES={pickup_person=true,embark=true}
-- The objective types of a pickup: the only ones for which the rule takes a person ('' = the type was not read)
M.BOT_PASSENGER_PICKUP_KINDS={pickup_person=true,talkto=true,['']=true}
-- The pickup types for which "the only choice that is not Goodbye" may be taken as come on board
M.BOT_PASSENGER_FALLBACK_KINDS={pickup_person=true,talkto=true}

local function read_text(ctx,pair)
 local ok,text=pcall(ctx.env.ReadText,pair[1],pair[2])
 if ok and type(text)=='string' and text~='' then
  return text
 end
 return nil
end

-- the active objective's type, without a leading 'objective.'
local function objective_type(ctx)
 return (tostring(ctx.objective_type or ''):gsub('^objective%.',''))
end

-- A container's digits and Lua ID: the station or ship this object is in (read only), or nil.
local function container_of(ctx,lua)
 local ok,container=pcall(ctx.env.GetContextByClass,lua,'container',false)
 if not ok or not container then
  return nil
 end
 local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(container))
 if digits=='0' then
  return nil
 end
 return digits,container
end

-- Where the player's ship is docked (digits), nil in space, '?' docked where the container cannot be read.
local function docked_at(ctx)
 if not ctx.is_docked() then
  return nil
 end
 return container_of(ctx,ctx.lua_id(ctx.ship)) or '?'
end

-- The stock ship menu of a passenger choice, when it is on this client's screen.
local function ship_menu(ctx)
 local find=ctx.tools and ctx.tools.menu
 if type(find)~='function' then
  return nil
 end
 local ok,menu=pcall(find,'PlatformUndockMenu')
 if ok and type(menu)=='table' and menu.shown and menu.mode=='movepassenger' then
  return menu
 end
 return nil
end

-- The talk's options: {index, text} of the selectable ones.
local function options(ctx)
 local out={}
 if type(ctx.env.GetDialogOption)~='function' then
  return out
 end
 for i=1,6 do
  local ok,text,selectable=pcall(ctx.env.GetDialogOption,i)
  text=ok and tostring(text or '') or ''
  if text~='' and selectable then
   out[#out+1]={index=i,text=text}
  end
 end
 return out
end

-- The one option that is neither Goodbye nor the stock "Deliver..." list, when there is exactly one.
local function only_other_option(ctx,list)
 local goodbye=read_text(ctx,M.BOT_PASSENGER_GOODBYE)
 local deliver=read_text(ctx,M.BOT_PASSENGER_DELIVER)
 local other=nil
 for _,option in ipairs(list) do
  if option.text==deliver then
   return nil      -- a hand-in talk, not a boarding one
  end
  if option.text~=goodbye then
   if other then
    return nil
   end
   other=option.index
  end
 end
 return other
end

-- The "come on board" choice among the talk's options: its index and how it was known ('text' or 'only'), or nil.
-- `fallback`: a transport mission's pickup talk, where the one choice that is not Goodbye is it.
local function board_choice(ctx,list,fallback)
 for _,pair in ipairs(M.BOT_PASSENGER_CHOICES) do
  local text=read_text(ctx,pair)
  if text then
   for _,option in ipairs(list) do
    if option.text==text then
     return option.index,'text'
    end
   end
  end
 end
 if fallback then
  local other=only_other_option(ctx,list)
  if other then
   return other,'only'
  end
 end
 return nil
end

local function is_wait_text(ctx)
 for _,pair in ipairs(M.BOT_PASSENGER_WAIT_TEXTS) do
  local text=read_text(ctx,pair)
  if text and ctx.text==text then
   return true
  end
 end
 return false
end

-- A mission whose name is one of the stock passenger pickups without the transport type word.
local function is_passenger_name(ctx)
 local name=ctx.mission and ctx.mission.name
 if type(name)~='string' or name=='' then
  return false
 end
 for _,pair in ipairs(M.BOT_PASSENGER_MISSION_NAMES) do
  if read_text(ctx,pair)==name then
   return true
  end
 end
 return false
end

-- The per-mission state (ctx.state.passenger_*), fresh for each mission.
local function mission_state(ctx)
 local S=ctx.state
 if S.passenger_for~=ctx.mission.id then
  S.passenger_for=ctx.mission.id
  S.passenger_known=false       -- seen to be a passenger mission (its choice or its ship menu)
  S.passenger_talk_npc=nil      -- the person this rule talks to, its readings and its talks
  S.passenger_talk_wait=0
  S.passenger_talks={}
  S.passenger_empty={}          -- talks per person that showed no choice
  S.passenger_skip={}           -- people left to the other rules after M.BOT_PASSENGER_TALKS such talks
  S.passenger_chose=nil         -- the reading of the last "come on board" choice
  S.passenger_choices=0         -- and how many were made
  S.passenger_menus=0
  S.passenger_menu_seen=0
  S.passenger_undock_at=nil
  S.passenger_docks={}          -- docking flights per container
  S.passenger_fly=nil           -- the container the autopilot flies to (far from it)
 end
 return S
end

-- A talk is under way: the choice, or the end of this rule's own talk when the objective is no pickup any more.
local function plan_talking(ctx,S,kind,known)
 local talking=S.passenger_talk_npc
 local own_talk=talking~=nil
 local target_person=ctx.kind=='object' and ctx.class=='npc'
 if not talking and target_person and ctx.state.talk_npc==ctx.target_id then
  talking=ctx.state.talk_npc     -- a talk the built-in npc rule started with the objective's person
 end
 if not talking then
  return nil
 end
 if not M.BOT_PASSENGER_PICKUP_KINDS[kind] then
  if own_talk then
   return {way='talk_end',npc=talking,kind=kind}
  end
  return nil
 end
 local fallback=own_talk and known and M.BOT_PASSENGER_FALLBACK_KINDS[kind] and
  (ctx.words.transport==true or kind=='pickup_person')
 local index,how=board_choice(ctx,options(ctx),fallback)
 local more=S.passenger_choices<M.BOT_PASSENGER_CHOICES_MAX
 local again=not S.passenger_chose or ctx.readings-S.passenger_chose>=M.BOT_TRY_READINGS
 if index and more and again then
  return {way='choice',index=index,how=how,npc=talking}
 end
 return nil
end

-- The passenger as the objective's target, in a known passenger mission at a pickup: talk, hold or dock.
local function plan_person(ctx,S)
 local container,container_lua=container_of(ctx,ctx.target_lua)
 if not container then
  return nil
 end
 if container==ctx.plain(ctx.ship) then
  return {way='hold',kind='aboard'}         -- the passenger is already in the own ship
 end
 local here=docked_at(ctx)
 if here=='?' then
  return {way='hold',kind='dock_unread'}    -- docked, but where cannot be read: no undock on a guess
 end
 if here==container then
  if S.passenger_menus>=M.BOT_PASSENGER_MENUS then
   return {way='hold',kind='ship_unfit'}    -- the own ship was refused twice: only another ship would do
  end
  if S.passenger_choices>=M.BOT_PASSENGER_CHOICES_MAX then
   return {way='hold',kind='no_ship_menu'}  -- the choice was taken, the MD's ship menu never came
  end
  if S.passenger_skip[ctx.target_id] then
   return nil
  end
  return {way='talk',npc=ctx.target_id,container=container}
 end
 local class=ctx.class_of(ctx.u64(container))
 if class=='station' or class=='ship' then
  return {way='dock',to=container,to_lua=container_lua,why='passenger',here=here}
 end
 return nil
end

-- Whether this mission is known to carry passengers: seen to (its choice or its ship menu), its type word, an
-- objective type only passenger missions set, or its name.
local function known_mission(ctx,S,kind)
 local words=ctx.words or {}
 return S.passenger_known or words.transport==true or M.BOT_PASSENGER_OBJECTIVES[kind]==true or is_passenger_name(ctx)
end

-- Whether the objective waits for the passenger: boarding or leaving (wait, embark), the stock wait text when X4 names
-- no type, or the own ship as the target (the passenger has walked in).
local function waiting_now(ctx,kind)
 local waiting=kind=='wait' or kind=='embark'
 local wait_text=kind=='' and ctx.kind=='place' and is_wait_text(ctx)
 local own_ship_target=ctx.kind=='object' and ctx.target_id==ctx.plain(ctx.ship)
 return waiting or wait_text or own_ship_target
end

-- A container the ship can dock at: a station, or an L or XL ship (S and M ships have no dock for it).
local function dockable(ctx,id)
 local ok,yes=pcall(function()
  return ctx.C.IsComponentClass(id,'station') or ctx.C.IsComponentClass(id,'ship_l') or
   ctx.C.IsComponentClass(id,'ship_xl')
 end)
 return ok and yes==true
end

-- What the rule would do this reading: {way=..., ...}, or nil when it stands aside.
local function plan(ctx)
 if not ctx.has_ship or not ctx.mission then
  return nil
 end
 local S=mission_state(ctx)
 local kind=objective_type(ctx)
 local known=known_mission(ctx,S,kind)
 -- the ship menu that follows this bot's own choice
 if S.passenger_chose then
  local menu=ship_menu(ctx)
  if menu then
   return {way='menu',menu=menu}
  end
 end
 local talk_plan=plan_talking(ctx,S,kind,known)
 if talk_plan then
  return talk_plan
 end
 -- the wait for the boarding (or the embark on the own ship): hold
 if known and waiting_now(ctx,kind) then
  return {way='hold',kind=kind~='' and kind or 'wait'}
 end
 if ctx.kind~='object' or not known then
  return nil
 end
 -- the passenger, at a pickup only (a later objective on the same person is another rule's)
 if ctx.class=='npc' then
  if not M.BOT_PASSENGER_PICKUP_KINDS[kind] then
   return nil
  end
  return plan_person(ctx,S)
 end
 -- the destination (or the start) is a ship it can dock at: dock at it
 local dock_kind=kind=='dockat' or kind==''
 if ctx.class=='ship' and not ctx.fight and not ctx.words.escort and dock_kind and dockable(ctx,ctx.target) then
  local here=docked_at(ctx)
  if here=='?' then
   return {way='hold',kind='dock_unread'}
  end
  return {way='dock',to=ctx.target_id,to_lua=ctx.target_lua,why='ship',here=here}
 end
 return nil
end

-- The ship menu: the own ship's row as a click picks it; a menu still on screen after that is closed.
local function pick_ship(ctx,menu)
 local S=ctx.state
 local own=ctx.plain(ctx.ship)
 S.passenger_menu_seen=S.passenger_menu_seen+1
 if S.passenger_menu_seen>1 then
  -- the pick did not close it: the ship is not listed or not allowed (its size, no free seat for a person)
  S.passenger_menus=S.passenger_menus+1
  S.passenger_menu_seen=0
  S.passenger_chose=nil
  local ok=pcall(function()
   ctx.env.Helper.closeMenu(menu,'close')
   if type(menu.cleanup)=='function' then
    menu.cleanup()
   end
  end)
  return 'passenger menu_close stayed='..S.passenger_menus..' ok='..tostring(ok)
 end
 local map=type(menu.rowDataMap)=='table' and menu.rowDataMap[menu.defaulttable] or nil
 local row
 local data
 local listed=0
 for map_row,ship in pairs(type(map)=='table' and map or {}) do
  listed=listed+1
  if ctx.plain(ship)==own then
   row=map_row
   data=ship
  end
 end
 if not row then
  return 'passenger ship_not_listed ship='..own..' listed='..listed
 end
 local white=type(menu.modeparam)=='table' and menu.modeparam[1]
 local allowed=type(white)~='table' or white[data]~=nil
 if type(menu.onRowChanged)=='function' then
  pcall(menu.onRowChanged,row,data,menu.defaulttable)
 end
 local ok,why=pcall(menu.onSelectElement)
 return 'passenger ship_pick ship='..own..' row='..tostring(row)..' allowed='..tostring(allowed)..
  (ok and '' or ' error='..ctx.word(why))
end

-- A talk with the passenger: started, waited for, cancelled and started again; after M.BOT_PASSENGER_TALKS talks that
-- showed no choice the person is left to the other rules.
local function talk(ctx,p)
 local S=ctx.state
 local env=ctx.env
 if S.passenger_talk_npc==p.npc then
  S.passenger_talk_wait=S.passenger_talk_wait+1
  if S.passenger_talk_wait<M.BOT_TRY_READINGS then
   return 'passenger talk_wait npc='..p.npc..' options='..#options(ctx)
  end
  env.CancelConversation()
  S.passenger_talk_npc=nil
  local empty=(S.passenger_empty[p.npc] or 0)+1
  S.passenger_empty[p.npc]=empty
  if empty>=M.BOT_PASSENGER_TALKS then
   S.passenger_skip[p.npc]=true
   return 'passenger give_up npc='..p.npc..' talks='..empty..' no_choice'
  end
  return 'passenger talk_cancel npc='..p.npc..' no_choice'
 end
 S.passenger_talks[p.npc]=(S.passenger_talks[p.npc] or 0)+1
 S.passenger_talk_npc=p.npc
 S.passenger_talk_wait=0
 env.StartConversationFromMenu('default',ctx.target_lua)
 return 'passenger talk npc='..p.npc..' at='..p.container..' try='..S.passenger_talks[p.npc]
end

-- The objective moved on from the pickup while this rule's own talk is open: end it (a later talk is another rule's).
local function talk_end(ctx,p)
 local S=ctx.state
 S.passenger_talk_npc=nil
 ctx.env.CancelConversation()
 return 'passenger talk_end npc='..p.npc..' objective='..ctx.word(p.kind~='' and p.kind or '-')
end

-- The choice: "come on board" when docked at the passenger's container; not docked there, the talk ends and the ship
-- docks first (the ship menu lists only ships docked there).
local function choose(ctx,p)
 local S=ctx.state
 S.passenger_known=true
 S.passenger_talk_npc=nil
 -- a talk the built-in npc rule started is answered here: it is not waited for again, and the npc rule may talk to
 -- this person again later (the hand-in of a later objective)
 ctx.state.talk_npc=nil
 if type(ctx.state.talked)=='table' then
  ctx.state.talked[p.npc]=nil
 end
 if ctx.kind=='object' and ctx.class=='npc' and ctx.target_id==p.npc then
  local container=container_of(ctx,ctx.target_lua)
  local here=docked_at(ctx)
  if container and here~=container then
   ctx.env.CancelConversation()
   return 'passenger talk_cancel npc='..p.npc..' not_docked_at='..container
  end
 end
 S.passenger_chose=ctx.readings
 S.passenger_choices=S.passenger_choices+1
 S.passenger_menu_seen=0
 ctx.env.SelectDialogOption(p.index)
 return 'passenger board choice='..p.index..' by='..p.how..' npc='..p.npc
end

-- Far from the container (another sector, or beyond the docking range): the autopilot to it, asked once per container.
local function fly_to(ctx,p)
 local S=ctx.state
 if ctx.C.IsAutoPilotActive() and S.passenger_fly==p.to then
  return 'passenger flying to='..p.to
 end
 S.passenger_fly=p.to
 ctx.env.StartAutoPilot(p.to_lua)
 return 'passenger fly '..p.why..' to='..p.to..' distance='..math.floor(ctx.distance or -1)
end

-- Docking at a container: undocked first from another one; the autopilot while far; a flight that ended undocked is
-- flown again, at most M.BOT_PASSENGER_DOCKS_MAX times.
local function dock(ctx,p)
 local S=ctx.state
 if p.here==p.to then
  ctx.settle()
  return 'passenger docked at='..p.to
 end
 if p.here then
  if S.passenger_undock_at and ctx.readings-S.passenger_undock_at<M.BOT_PASSENGER_UNDOCK_AGAIN then
   return 'passenger undocking from='..p.here
  end
  S.passenger_undock_at=ctx.readings
  ctx.state.docked_at=nil
  local answer=X4LAN_MISSION_BOT.undock(ctx)
  return 'passenger undock from='..p.here..' answer='..ctx.word(answer~=nil and ffi.string(answer) or 'nil')
 end
 S.passenger_undock_at=nil
 local far=not ctx.same_sector or (ctx.distance or -1)<0 or ctx.distance>M.BOT_DOCK_RANGE
 if far then
  return fly_to(ctx,p)
 end
 S.passenger_fly=nil
 local flights=S.passenger_docks[p.to] or 0
 if flights>=M.BOT_PASSENGER_DOCKS_MAX then
  ctx.settle()
  return 'passenger dock_give_up to='..p.to..' flights='..flights
 end
 flights=flights+1
 S.passenger_docks[p.to]=flights
 return 'passenger dock '..p.why..' to='..p.to..' try='..flights..' '..ctx.start_docking(p.to)
end

-- The person of this rule's own talk, for ctx.talking_with (the module's TALKERS).
M.talker{name='passenger',with=function(ctx)
 local state=ctx.state
 return type(state)=='table' and state.passenger_talk_npc or nil
end}

M.reader{name='passenger',order=20,read=function(ctx)
 ctx.passenger_wait=false
 if not (ctx.has_ship and type(ctx.state)=='table' and type(ctx.mission)=='table') then
  return
 end
 local S=mission_state(ctx)
 local kind=objective_type(ctx)
 ctx.passenger_wait=known_mission(ctx,S,kind) and waiting_now(ctx,kind) and true or false
end}

M.rule{name='passenger',order=94,
 when=function(ctx)
  if type(ctx.state)~='table' then
   return false
  end
  local p=plan(ctx)
  ctx.state.passenger_plan=p
  return p~=nil
 end,
 act=function(ctx)
  local p=ctx.state.passenger_plan
  ctx.state.passenger_plan=nil
  ctx.guns(false)
  if p.way=='menu' then
   return pick_ship(ctx,p.menu)
  elseif p.way=='choice' then
   return choose(ctx,p)
  elseif p.way=='talk_end' then
   return talk_end(ctx,p)
  elseif p.way=='hold' then
   ctx.settle()
   return 'passenger hold '..p.kind
  elseif p.way=='talk' then
   ctx.settle()
   return talk(ctx,p)
  end
  return dock(ctx,p)
 end}
