-- Joining a guild (rules, a reader and two plan ops of the mission bot, tools/dev/native_gate_mission_bot.lua): the
-- trade guilds (Antigone, Teladi, the Segaris Pioneers) and the Scale Plate Pact take a player as a person joins them
-- (base/md/x4ep1_trade_subscriptions.xml, x4ep1_pirates_subscriptions.xml, ego_dlc_terran x4ep1_trade_terran.xml):
--  1. be in the guild's space, where its scripts place a contact (missionactor, remote=false) in an interior of the
--     faction's headquarters, else of a station of the faction in the player's sector (the trade guilds: a shipyard,
--     an equipment dock or a trade station; Scale Plate: any station with a walkable room). The interior's name is the
--     guild's office text (M.GUILDS office: {30205,3}, {30204,3}, {30208,3}; Scale Plate a bar, {20007,1031});
--  2. dock there: 5 s later the contact greets the player and the intro mission appears (type fight, one talkto
--     objective on the contact, or on the station while the contact is not in a room; its name is the mission group's,
--     {page,1}). Only for player 1: Introduction_Player_Landed compares player.ship with the docked ship;
--  3. talk to the contact: "I'm here about the guild" (subscribe_request), then the Join choice with the fee
--     (subscribe_start: 50,000 Cr, Teladi 80,000, Pioneers 40,000). The trade guilds end the intro mission as
--     completed at subscribe_start; Scale Plate ends it already when the talk starts (event_conversation_started), so
--     the bot reads no mission for the rest of that talk and asks no rule: the op guild_talk plays it on;
--  4. the guild's thread offers appear (the map's Guild offers: offers of the guild's mission group); one is accepted
--     as the offer menu accepts it, by the plan op offer_take (native_gate_bot_op_offer_take.lua) with WAY 'thread'
--     and the guild's group.
--
-- reader guild (order 20): ctx.guild_info (the guild's entry of M.GUILDS, or nil) for a mission of a guild's mission
--   group (GetMissionGroupDetails2, as the map groups its Guild list; or the mission's name is the group's name, the
--   intro's), ctx.guild_intro (the mission is the guild's intro) and the row word guild=<faction>[/intro].
-- rule guild (order 80): the intro mission. A talk, never a fight: missiontype.fight made the fight rule shoot the
--   contact's station, and its target-less moments the hunt (90) and the guidance flight (100), so it comes before
--   both. The fee from the Wallet cheat (credits are an allowed cheat) when the account holds less; docking at the
--   contact's station (the bot's docking flight, ctx.start_docking); then the talk, in two ways, each tried until the
--   talk shows the guild's choices or M.GUILD_TALK_WAIT readings pass without them (the next way then; the last one
--   is followed by the first again):
--     comm    the talk from where the player is (the interact menu's Talk: StartConversationFromMenu 'default')
--     office  as a person walks there: up from the seat (the get-up key), the transporter to the contact's office
--             (TransportPlayerToTarget through the probe's tools.transport_to, the transporter menu's "Travel to":
--             the target named as the guild's office text, or the contact's room), then the talk face to face
--   Who picks the choices: the talk rule (native_gate_bot_talk.lua, order 45) when it is loaded and reads X4's
--   conversation (ctx.talk_known): its policy holds the guild's choices, it answers first while a talk runs, and this
--   rule only brings the player to the talk and starts it. Without it, this rule picks them itself, by their text ids
--   (read with ReadText at run time, no game text here): Join (its text begins as {1002,3020704}/{1002,3000407}
--   before the fee), "Shall I get started?", the guild's "I'm here about the guild", "Is there some work going?",
--   "What kind of jobs ...?"; never "I would like to stop". Options that name none of them: listened to for
--   M.GUILD_TALK_WAIT readings, then the talk is cancelled and the next way tried. The Join chosen and the mission
--   still there after M.GUILD_JOIN_READINGS readings (the funds were short): the wallet again and a new talk.
--   Each talk the rule starts is handed over to the op guild_talk (tools.guild_handover[faction]: the contact and its
--   station), which plays it on once the mission is gone.
-- rule guild_goal (order 80): no mission yet or any more (ctx.kind 'goal' with ctx.goal={kind='guild', faction=...,
--   thread={page,id} optional}: the bot op's goal. NOT REACHED YET: native_gate_mission_bot.lua asks no rule while
--   no mission is listed; it needs the goal hook there, a 5th entry of the bot op made into ctx.goal with ctx.kind
--   'goal' when newest() finds nothing): the guild's thread offer accepted when one is listed (offer_take 'thread');
--   else the wallet, the docking flight to the guild's station (the faction's HQ, a station of the faction in the
--   player's sector as the guild's script picks one, else the station of its representative) and the wait for the
--   invitation there.
-- op {tick,'guild_talk',FACTION[,CONTACT]} (scoped, as a person's click; a plan repeats it with 'every' while the
--   bot runs): the guild's talk while no rule can play it: the Scale Plate talk after its intro mission is gone,
--   a talk without an intro mission (player 2, who is never invited; the uninvited "Is there some work going?").
--   It picks the guild's choices in an open talk as the rule does; with no talk open it starts one with the contact
--   (CONTACT, else the one the rule handed over), at most M.GUILD_OP_TALKS times. It stands aside while the bot has
--   a mission of its own to play (the guild's intro: the rule; another one with the talk rule loaded: the talk rule
--   owns the dialog). The Join counts as done when the account went down by the fee ('joined paid=N'); otherwise,
--   M.GUILD_JOIN_READINGS calls later, the wallet again and a new talk.
-- op {tick,'guild_look',FACTION}: read only: the guild's station (and how it was found), its offers, the money, the
--   guild's missions of this client's list.
--
-- Captured calls only (the UI replay's): StartConversationFromMenu, SelectDialogOption, CancelConversation (the
-- conversation family, K.CONVERSATION), TransportPlayerToTarget (presentation/ui/menus/ui_compslot.h: slot 1 to any place, a slot
-- 2..N while it walks: hence the get-up first), the get-up key (gate.pilot_stock_inject 'action', the input record),
-- AddUITriggeredEvent (K.GLOBALS: the Wallet cheat), the offer's accept through offer_take (SignalObject, K.GLOBALS),
-- and the bot's own docking flight and UndockPlayerShip. Everything else is read: GetMissionGroupDetails2,
-- GetDialogOption, IsConversationActive, ReadText, GetPlayerMoney, GetNumHQs/GetHQs, GetFactionRepresentative,
-- GetContainedStationsByOwner, GetComponentData, GetContextByClass, the transporter's targets.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* id; const char* name; bool isstory; } MissionGroupDetails2;',
  'MissionGroupDetails2 GetMissionGroupDetails2(uint64_t missionid);',
  'uint32_t GetNumHQs(const char* factionid);',
  'uint32_t GetHQs(UniverseID* result, uint32_t resultlen, const char* factionid);',
  'UniverseID GetFactionRepresentative(const char* factionid);',
  'bool IsConversationActive(void);'}) do
 pcall(ffi.cdef,line)
end

-- The guilds a player joins in a talk: faction, mission group, text page, fee, the text ids of their own choices, the
-- name of the interior the contact waits in (office), and which stations of the faction its script places the
-- contact on when the faction has no headquarters ('important': shipyard, equipment dock, trade station; 'any').
M.GUILDS={
 {faction='antigone',group='antigone_trade_guild',page=30205,fee=50000,request={1002,3020501},join={1002,3020704},
  office={30205,3},stations='important'},
 {faction='teladi',group='teladi_trade_guild',page=30204,fee=80000,request={1002,3020401},join={1002,3000407},
  office={30204,3},stations='important'},
 {faction='pioneers',group='pioneers_trade_guild',page=30208,fee=40000,request={1002,3020401},join={1002,3020704},
  office={30208,3},stations='important'},
 {faction='scaleplate',group='scaleplate_pirates',page=30207,fee=50000,request={1002,3020703},join={1002,3020704},
  ask={1002,3020701},request2={1002,3020702},office={20007,1031},stations='any'},
}
-- The talk's choices every guild shares (the sections subscribe_start, subscribe_ask_info, subscribe_request_2,
-- abort_intro), and the order the bot picks in.
M.GUILD_START={1002,3000403}
M.GUILD_ASK={1002,3000401}
M.GUILD_REQUEST2={1002,3000406}
M.GUILD_ABORT={1002,3000405}
M.GUILD_PICK={'join','start','request','request2','ask'}
M.GUILD_WAYS={'comm','office'}
M.GUILD_TALK_WAIT=10        -- readings a talk may show no guild choice before the next way (the contact's lines
                            -- after a choice hide the options for a while: a silent talk is waited for, not cancelled)
M.GUILD_JOIN_READINGS=4     -- readings after the Join before it counts as refused (the fee)
M.GUILD_CHOICE_GAP=2        -- readings before the same choice is made again (the click applies a few ticks later)
M.GUILD_SPARE=10000         -- credits beyond the fee
M.GUILD_HOPS=3              -- transporter trips towards the office at most
M.GUILD_GET_UPS=3           -- get-up presses at most
M.GUILD_KEY_GET_UP=0x115    -- INPUT_ACTION_GET_UP (tools/dev/station_walk_test.py)
M.GUILD_ROOM_NEAR=60        -- a dynamic interior's corridor and office have IDs this near (tools.room_named)
M.GUILD_UNDOCK_READINGS=5   -- readings an undock may take before it is asked again (the ship stays docked meanwhile)
M.GUILD_OP_TALKS=3          -- talks the op guild_talk starts at most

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

-- A text id read as the game shows it ('' when it cannot be read).
local function read(env,id)
 if not (id and env.ReadText) then
  return ''
 end
 local ok,text=pcall(env.ReadText,id[1],id[2])
 return ok and type(text)=='string' and text or ''
end

-- A name as one word of a row.
local function row_word(text)
 local joined=tostring(text):gsub('%s+','_')
 return joined
end

-- The fixed part of a choice whose text the script fills in (the fee): what comes before the first '$', '(', '\' or
-- '{', without the blanks at its end.
function M.guild_stem(text)
 local stem=tostring(text or ''):match('^([^%$%(\\{]*)') or ''
 return (stem:gsub('%s+$',''))
end

function M.guild_by_faction(faction)
 for _,entry in ipairs(M.GUILDS) do
  if entry.faction==faction or entry.group==faction then
   return entry
  end
 end
 return nil
end

-- The mission group of a mission or an offer (the map's Guild grouping): its id, '' when none can be read.
function M.guild_group_of(C,id)
 local ok,details=pcall(function() return C.GetMissionGroupDetails2(id) end)
 if not ok or details==nil then
  return ''
 end
 return text_of(details.id)
end

-- The guild of a mission: by its mission group, or by its name when it is a group's name (the intro).
function M.guild_of_mission(env,C,mid,name)
 local group=M.guild_group_of(C,mid)
 for _,entry in ipairs(M.GUILDS) do
  if group~='' and entry.group==group then
   return entry,name~=nil and name==read(env,{entry.page,1})
  end
 end
 if group=='' and name then
  for _,entry in ipairs(M.GUILDS) do
   if name==read(env,{entry.page,1}) then
    return entry,true
   end
  end
 end
 return nil,false
end

M.reader{name='guild',order=20,read=function(ctx)
 ctx.guild_info,ctx.guild_intro=M.guild_of_mission(ctx.env,ctx.C,ctx.mid,ctx.mission and ctx.mission.name)
 ctx.guild_faction=ctx.guild_info and ctx.guild_info.faction or nil
 if ctx.guild_info then
  ctx.row_extra[#ctx.row_extra+1]='guild='..ctx.guild_info.faction..(ctx.guild_intro and '/intro' or '')
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- Reads of the world (each in a pcall: nil when it cannot be read).

local function digits(env,id)
 if id==nil then
  return nil
 end
 local ok,value=pcall(env.ConvertIDTo64Bit,id)
 local text=tostring(ok and value or id):match('(%d+)')
 if not text or text=='0' then
  return nil
 end
 return text
end
local function context_of(env,lua,class)
 local ok,found=pcall(env.GetContextByClass,lua,class,false)
 return ok and found or nil
end
local function money(env)
 local ok,value=pcall(env.GetPlayerMoney)
 return ok and tonumber(value) or nil
end
-- Whether X4 runs a conversation (the stock helper's read): true, false, or nil when it cannot be read.
local function conversation_active(C)
 local ok,active=pcall(function() return C.IsConversationActive() end)
 if not ok then
  return nil
 end
 return active==true
end

-- The faction's first headquarters (GetHQs, as the diplomacy menu lists it): its digits, or nil.
function M.guild_hq(C,faction)
 local ok,hq=pcall(function()
  local count=tonumber(C.GetNumHQs(faction)) or 0
  if count==0 then
   return nil
  end
  local list=ffi.new('UniverseID[?]',count)
  count=tonumber(C.GetHQs(list,count,faction)) or 0
  if count==0 then
   return nil
  end
  return tostring(list[0]):match('(%d+)')
 end)
 if not ok or hq==nil or hq=='0' then
  return nil
 end
 return hq
end

-- A station of the faction in the ship's sector that the guild's script would place its contact on: for the trade
-- guilds a shipyard, an equipment dock or a trade station, for Scale Plate any station. Its digits, or nil.
local function sector_station(env,ship_lua,guild)
 if not ship_lua then
  return nil
 end
 local ok,sector=pcall(env.GetComponentData,ship_lua,'sectorid')
 local listed,stations=pcall(env.GetContainedStationsByOwner,guild.faction,ok and sector or nil)
 for _,station in ipairs(listed and type(stations)=='table' and stations or {}) do
  if guild.stations=='any' then
   return digits(env,station)
  end
  local read_ok,yard,equipment,trade=pcall(env.GetComponentData,station,'isshipyard','isequipmentdock','istradestation')
  if read_ok and (yard or equipment or trade) then
   return digits(env,station)
  end
 end
 return nil
end

-- The station of the guild's contact, as its script picks one: the faction's headquarters, else a station of the
-- faction in the ship's sector (sector_station); else, to be in the guild's space at all, the station of the faction's
-- representative. Returns the station's digits and how it was found ('hq', 'sector', 'rep'), or nil.
function M.guild_station(env,C,ship_lua,guild)
 local hq=M.guild_hq(C,guild.faction)
 if hq then
  return hq,'hq'
 end
 local in_sector=sector_station(env,ship_lua,guild)
 if in_sector then
  return in_sector,'sector'
 end
 local ok,representative=pcall(function() return C.GetFactionRepresentative(guild.faction) end)
 local representative_digits=ok and tostring(representative):match('(%d+)') or nil
 if representative_digits and representative_digits~='0' then
  local representative_lua=env.ConvertStringToLuaID(representative_digits)
  local station=digits(env,context_of(env,representative_lua,'station'))
  if station then
   return station,'rep'
  end
 end
 return nil
end

-- The guild's offers this client's menus list (its mission group's), in the lists' order.
function M.guild_offers(tools,guild)
 local out={}
 local env=tools.env
 local C=tools.C
 local ok,offers=pcall(tools.missions.offers)
 for _,offer in ipairs(ok and type(offers)=='table' and offers or {}) do
  if M.guild_group_of(C,env.ConvertStringTo64Bit(offer.id))==guild.group then
   out[#out+1]=offer
  end
 end
 return out
end

-- The guild's thread offer taken by the plan op offer_take (WAY 'thread', the guild's group; with thread={page,id}
-- the one of that name): the row's words when it accepted one, else nil (none listed, taken before, or no op).
function M.guild_take_thread(tools,guild,thread)
 local offer_take=M.ops.offer_take
 if not offer_take then
  return nil
 end
 local page=thread and thread[1] or 0
 local id=thread and thread[2] or 0
 local entry={0,'offer_take',page,id,'thread',guild.group}
 local ok,result=pcall(offer_take.call,entry,tools)
 if ok and type(result)=='string' and result:find('^accepted') then
  return 'guild take '..result
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The bot's per-mission state (ctx.state.guild): a new mission (or goal) starts it afresh.

local function new_run(key)
 return {key=key,way=1,round=1,hops=0,get_ups=0,chosen={},talk=nil,talk_wait=0}
end

local function guild_state(ctx,key)
 local run=ctx.state.guild
 if not run or run.key~=key then
  run=new_run(key)
  ctx.state.guild=run
 end
 return run
end

-- The fee: the Wallet cheat when the account holds less (once, until a Join is refused or the next way is tried).
local function wallet(env,cheat,run,guild)
 if run.wallet then
  return nil
 end
 run.wallet=true
 local have=money(env)
 if have and have>=guild.fee+M.GUILD_SPARE then
  return nil
 end
 local credits=guild.fee+M.GUILD_SPARE-(have or 0)
 cheat('Wallet',{credits=credits})
 return 'wallet credits='..credits
end

-- Whether the player is at the station: its ship docked there (docked by the bot, or found docked there), or the
-- player on foot on it. The second answer: whether the ship is docked at all.
local function at_station(ctx,station)
 local env=ctx.env
 if ctx.has_ship then
  if not ctx.is_docked() then
   return false,false
  end
  if ctx.state.docked_at==station then
   return true,true
  end
  local here=digits(env,context_of(env,ctx.lua_id(ctx.ship),'station'))
  return here==station,true
 end
 local here=digits(env,context_of(env,ctx.lua_id(ctx.C.GetPlayerID()),'station'))
 return here==station,false
end

-- Docking at the station (from a dock elsewhere: undock first, asked once per M.GUILD_UNDOCK_READINGS readings,
-- because the ship counts as docked until it has left).
local function go_dock(ctx,run,station)
 ctx.settle()
 local here,docked=at_station(ctx,station)
 if here then
  run.undock_at=nil
  return nil
 end
 if docked then
  if run.undock_at and ctx.readings-run.undock_at<M.GUILD_UNDOCK_READINGS then
   return 'undocking n='..(ctx.readings-run.undock_at)
  end
  run.undock_at=ctx.readings
  ctx.state.docked_at=nil
  local answer=X4LAN_MISSION_BOT.undock(ctx)
  return 'undock '..(answer~=nil and text_of(answer) or 'nil')
 end
 run.undock_at=nil
 return ctx.start_docking(station)
end

-- The talk's options (1..6) as the dialog menu reads them: {text, selectable} for those with a text.
local function options(env)
 local out={}
 if not env.GetDialogOption then
  return out
 end
 for i=1,6 do
  local ok,text,selectable=pcall(env.GetDialogOption,i)
  text=ok and tostring(text or '') or ''
  if text~='' then
   out[#out+1]={index=i,text=text,selectable=selectable and true or false}
  end
 end
 return out
end

-- Which of the guild's choices an option's text is ('join', 'start', 'request', 'request2', 'ask', 'abort'), or nil.
function M.guild_choice(env,guild,text)
 local join=M.guild_stem(read(env,guild.join))
 if join~='' and #join>=2 and text:sub(1,#join)==join then
  return 'join'
 end
 local by={start=M.GUILD_START,request=guild.request,request2=guild.request2 or M.GUILD_REQUEST2,
  ask=guild.ask or M.GUILD_ASK,abort=M.GUILD_ABORT}
 for _,kind in ipairs({'abort','start','request','request2','ask'}) do
  local want=read(env,by[kind])
  if want~='' and text==want then
   return kind
  end
 end
 -- the other guilds' "Is there some work going?" / "What kind of jobs ...?" (the pirates' own ids)
 if guild.request2 and text==read(env,M.GUILD_REQUEST2) then
  return 'request2'
 end
 if guild.ask and text==read(env,M.GUILD_ASK) then
  return 'ask'
 end
 return nil
end

-- One reading of an open talk (now: the reading's or the op call's count): the guild's choice picked, or nil when no
-- talk shows options. The second answer says whether the options were the guild's.
local function choose(env,run,guild,now)
 local shown=options(env)
 if #shown==0 then
  return nil
 end
 local found={}
 for _,option in ipairs(shown) do
  local kind=option.selectable and M.guild_choice(env,guild,option.text) or nil
  if kind and kind~='abort' and not found[kind] then
   found[kind]=option
  end
 end
 for _,kind in ipairs(M.GUILD_PICK) do
  local option=found[kind]
  if option then
   local last=run.chosen[kind]
   if last and now-last<M.GUILD_CHOICE_GAP then
    return 'talk chose='..kind..' wait',true
   end
   run.chosen[kind]=now
   if kind=='join' then
    run.joined_at=now
    run.money_at_join=money(env)
   end
   run.talk_wait=0
   env.SelectDialogOption(option.index)
   return 'talk choose='..kind..' option='..option.index,true
  end
 end
 return 'talk options='..#shown..' none_guild',false
end

-- The next way to the talk (after the last, the first again); the fee is checked again for it.
local function next_way(run,why)
 run.way=run.way+1
 if run.way>#M.GUILD_WAYS then
  run.way=1
  run.round=run.round+1
 end
 run.talk=nil
 run.hops=0
 run.get_ups=0
 run.wallet=nil
 return why..' next_way='..M.GUILD_WAYS[run.way]
end

-- The transporter target towards the contact: the office (its interior's name, the guild's office text), the
-- contact's room or the corridor beside it; else a hop to a place of the contact's station. Its index in
-- tools.transport_targets, its name, and whether it is only a hop.
local function office_target(ctx,guild,room,station)
 local tools=ctx.tools
 local env=ctx.env
 if not tools.transport_targets then
  return nil
 end
 local ok,targets=pcall(tools.transport_targets)
 if not ok or type(targets)~='table' then
  return nil
 end
 local office=read(env,guild.office)
 local room_number=tonumber(room or '')
 local near=nil
 local hop=nil
 for i,target in ipairs(targets) do
  local id=tostring(target.component):match('(%d+)')
  if office~='' and target.name==office then
   return i,target.name
  end
  if room and id==room then
   return i,target.name
  end
  local beside=room_number and id and math.abs(tonumber(id)-room_number)<=M.GUILD_ROOM_NEAR
  if not near and target.class=='room' and beside then
   near=i
  end
  if not hop and id and digits(env,context_of(env,env.ConvertStringToLuaID(id),'station'))==station then
   hop=i
  end
 end
 if near then
  return near,targets[near].name
 end
 if hop then
  return hop,targets[hop].name,true
 end
 return nil
end

-- The talk with the guild's contact handed over to the op guild_talk (for a talk that outlives its mission).
local function hand_over(tools,guild,contact,station)
 tools.guild_handover=tools.guild_handover or {}
 tools.guild_handover[guild.faction]={contact=contact,station=station,started=true}
end

-- Starting the talk with the contact.
local function talk(ctx,run,guild,contact,station,how)
 run.talk=ctx.readings
 run.talk_wait=0
 hand_over(ctx.tools,guild,contact,station)
 ctx.env.StartConversationFromMenu('default',ctx.lua_id(contact))
 return 'talk '..how..' npc='..contact
end

-- The office way: up from the seat, the transporter towards the contact's room, then the talk face to face.
local function office(ctx,run,guild,contact,station)
 local env=ctx.env
 if ctx.has_ship then
  if run.get_ups>=M.GUILD_GET_UPS then
   return next_way(run,'get_up failed')
  end
  run.get_ups=run.get_ups+1
  ctx.tools.gate.pilot_stock_inject('action',M.GUILD_KEY_GET_UP,0)
  return 'get_up n='..run.get_ups
 end
 local room=digits(env,context_of(env,ctx.lua_id(contact),'room'))
 local mine=digits(env,context_of(env,ctx.lua_id(ctx.C.GetPlayerID()),'room'))
 local near=room and mine and (mine==room or math.abs(tonumber(mine)-tonumber(room))<=M.GUILD_ROOM_NEAR)
 if near or run.hops>=M.GUILD_HOPS then
  return talk(ctx,run,guild,contact,station,near and 'office' or 'foot')
 end
 local index,name,is_hop=office_target(ctx,guild,room,station)
 if not index then
  return talk(ctx,run,guild,contact,station,'foot')
 end
 run.hops=run.hops+1
 local ok,result=pcall(ctx.tools.transport_to,index,nil)
 return 'transport '..(is_hop and 'hop' or 'office')..' to='..ctx.word(name)..' n='..run.hops..
  (ok and '' or ' failed='..ctx.word(result))
end

-- The open talk in a reading of the intro: the talk rule's (it answers first while a talk runs), or the guild's
-- choices picked here. Returns the action words, or nil when the rule goes on to the approach.
local function talk_reading(ctx,run,guild)
 local talk_rule=ctx.talk_known==true and M.talk_drive~=nil
 local chosen=nil
 if talk_rule then
  if ctx.talk_active==true then
   return 'talk held_by=talk_rule'
  end
 else
  local guildish=false
  chosen,guildish=choose(ctx.env,run,guild,ctx.readings)
  if chosen and guildish then
   return chosen
  end
 end
 if not run.talk then
  return nil
 end
 run.talk_wait=(run.talk_wait or 0)+1
 if run.talk_wait<M.GUILD_TALK_WAIT then
  return chosen and chosen..' listen' or 'talk wait n='..run.talk_wait
 end
 if chosen then
  ctx.env.CancelConversation()
 end
 return next_way(run,chosen and 'talk cancel' or 'talk silent')
end

-- The intro's contact and its station: the objective's person (its station, else its container), or only the
-- station while the contact is not in a room yet.
local function contact_and_station(ctx)
 if ctx.class=='npc' then
  local contact=ctx.target_id
  local contact_lua=ctx.lua_id(contact)
  local station=digits(ctx.env,context_of(ctx.env,contact_lua,'station')) or
   digits(ctx.env,context_of(ctx.env,contact_lua,'container'))
  return contact,station
 end
 if ctx.class=='station' then
  return nil,ctx.target_id
 end
 return nil,nil
end

-- The intro mission: the fee, the dock, the talk and its choices.
M.rule{name='guild',order=80,
 when=function(ctx)
  return ctx.guild_intro==true and ctx.guild_info~=nil
 end,
 act=function(ctx)
  local guild=ctx.guild_info
  local run=guild_state(ctx,'mission '..ctx.mission.id)
  local parts={'guild '..guild.faction}
  local function done(words)
   parts[#parts+1]=words
   return table.concat(parts,' ')
  end
  ctx.guns(false)
  local paid=wallet(ctx.env,ctx.cheat,run,guild)
  if paid then
   parts[#parts+1]=paid
  end
  -- a Join that left the mission in the list: the fee again, and a new talk
  if run.joined_at and ctx.readings-run.joined_at>=M.GUILD_JOIN_READINGS then
   run.joined_at=nil
   run.wallet=nil
   run.chosen={}
   run.talk=nil
   return done('join refused '..(wallet(ctx.env,ctx.cheat,run,guild) or 'fee_held'))
  end
  local talking=talk_reading(ctx,run,guild)
  if talking then
   return done(talking)
  end
  local contact,station=contact_and_station(ctx)
  if not station then
   return done('wait target='..ctx.class)
  end
  if ctx.has_ship then
   local docking=go_dock(ctx,run,station)
   if docking then
    return done(docking)
   end
  else
   local here=at_station(ctx,station)
   if not here then
    return done('wait on_foot_elsewhere')
   end
  end
  if not contact then
   return done('docked wait_contact')
  end
  if M.GUILD_WAYS[run.way]=='comm' then
   return done(talk(ctx,run,guild,contact,station,'comm'))
  end
  return done(office(ctx,run,guild,contact,station))
 end}

-- No mission: the guild's goal (see the header). ctx.goal={kind='guild', faction=<faction or group>, thread={page,id}}.
M.rule{name='guild_goal',order=80,
 when=function(ctx)
  return ctx.kind=='goal' and type(ctx.goal)=='table' and ctx.goal.kind=='guild' and
   M.guild_by_faction(ctx.goal.faction)~=nil
 end,
 act=function(ctx)
  local guild=M.guild_by_faction(ctx.goal.faction)
  local run=guild_state(ctx,'goal '..guild.faction)
  local taken=M.guild_take_thread(ctx.tools,guild,ctx.goal.thread)
  if taken then
   return taken
  end
  local parts={'guild '..guild.faction}
  local paid=wallet(ctx.env,ctx.cheat,run,guild)
  if paid then
   parts[#parts+1]=paid
  end
  if not ctx.has_ship then
   parts[#parts+1]='wait no_ship'
   return table.concat(parts,' ')
  end
  local station,how=M.guild_station(ctx.env,ctx.C,ctx.lua_id(ctx.ship),guild)
  if not station then
   parts[#parts+1]='no_station'
   return table.concat(parts,' ')
  end
  local docking=go_dock(ctx,run,station)
  if docking then
   parts[#parts+1]='station='..station..'/'..how..' '..docking
   return table.concat(parts,' ')
  end
  run.invite_wait=(run.invite_wait or 0)+1
  parts[#parts+1]='docked station='..station..' wait_invite n='..run.invite_wait
  return table.concat(parts,' ')
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The op guild_talk: the guild's talk while no rule can play it (see the header).

-- Whom the bot's newest mission leaves the dialog to: 'rule' (the guild's intro: the guild rule), 'talk_rule' (another
-- mission, with the talk rule loaded and X4's conversation readable: without that read the talk rule stands aside),
-- or nil (the op plays it).
local function dialog_owner(tools,guild)
 local env=tools.env
 local before=tools.missions.before or {}
 local ok,listed=pcall(tools.missions.missions_now)
 for _,listed_mission in ipairs(ok and type(listed)=='table' and listed or {}) do
  if not before[listed_mission.id] then
   local mission_digits=tostring(listed_mission.id):match('(%d+)') or '0'
   local mission=env.ConvertStringTo64Bit(mission_digits)
   local entry,intro=M.guild_of_mission(env,tools.C,mission,listed_mission.name)
   if entry==guild and intro then
    return 'rule'
   end
   if M.talk_drive and conversation_active(tools.C)~=nil then
    return 'talk_rule'
   end
   return nil
  end
 end
 return nil
end

local function op_run(tools,guild)
 tools.guild_talks=tools.guild_talks or {}
 local run=tools.guild_talks[guild.faction]
 if not run then
  run=new_run('op '..guild.faction)
  run.calls=0
  run.starts=0
  tools.guild_talks[guild.faction]=run
 end
 return run
end

-- After the Join: done when the account went down by the fee; refused (the wallet again, a new talk) when it has
-- not after M.GUILD_JOIN_READINGS calls. nil while it is too early to say.
local function op_join_result(run,guild,env,cheat)
 local have=money(env)
 if have and run.money_at_join and run.money_at_join-have>=guild.fee then
  run.joined=true
  run.paid=run.money_at_join-have
  return 'joined paid='..run.paid
 end
 if run.calls-run.joined_at<M.GUILD_JOIN_READINGS then
  return nil
 end
 run.joined_at=nil
 run.money_at_join=nil
 run.wallet=nil
 run.chosen={}
 run.talk=nil
 run.starts=0
 return 'join refused '..(wallet(env,cheat,run,guild) or 'fee_held')
end

-- No talk open: give the last one time to open, then start a new one with the contact.
local function op_start_talk(tools,run,guild,contact)
 if run.talk and run.talk_wait<M.GUILD_TALK_WAIT then
  run.talk_wait=run.talk_wait+1
  return 'talk wait n='..run.talk_wait
 end
 if not contact then
  return 'no_contact'
 end
 if run.starts>=M.GUILD_OP_TALKS then
  return 'gave_up talks='..run.starts
 end
 run.starts=run.starts+1
 run.talk=run.calls
 run.talk_wait=0
 tools.env.StartConversationFromMenu('default',tools.env.ConvertStringToLuaID(contact))
 return 'talk start npc='..contact..' n='..run.starts
end

function M.guild_talk_step(tools,guild,contact_arg)
 local env=tools.env
 local run=op_run(tools,guild)
 run.calls=run.calls+1
 local owner=dialog_owner(tools,guild)
 if owner then
  return 'wait dialog='..owner
 end
 if run.joined then
  return 'joined paid='..run.paid
 end
 local function cheat(control,values)
  env.AddUITriggeredEvent('X4LAN_UiReplay',control,values)
 end
 local handover=(tools.guild_handover or {})[guild.faction]
 -- the rule's talk counts as this op's own (it is waited for, never started twice)
 if handover and handover.started and not run.took_over then
  run.took_over=true
  run.talk=run.calls
 end
 if run.joined_at then
  local result=op_join_result(run,guild,env,cheat)
  if result then
   return result
  end
 end
 local parts={}
 local paid=wallet(env,cheat,run,guild)
 if paid then
  parts[#parts+1]=paid
 end
 local function done(words)
  parts[#parts+1]=words
  return table.concat(parts,' ')
 end
 local chosen,guildish=choose(env,run,guild,run.calls)
 if chosen and guildish then
  -- a talk with the guild's choices is open: the contact's lines after it are waited for, no new talk started
  run.talk=run.calls
  return done(chosen)
 end
 if chosen then
  -- options that are not the guild's: listened to; a talk of this op's (or the rule's) is cancelled after a while
  run.talk_wait=run.talk_wait+1
  if run.talk_wait<M.GUILD_TALK_WAIT or not run.talk then
   return done(chosen..' listen')
  end
  env.CancelConversation()
  run.talk=nil
  run.talk_wait=0
  return done('talk cancel')
 end
 if conversation_active(tools.C)==true then
  return done('talk lines')
 end
 local contact=contact_arg or (handover and handover.contact) or nil
 return done(op_start_talk(tools,run,guild,contact))
end

M.op{name='guild_talk',scoped=true,call=function(e,tools)
 local guild=M.guild_by_faction(e[3])
 if not guild then
  error('ui replay script: no guild '..tostring(e[3]))
 end
 local contact=nil
 if e[4]~=nil then
  contact=tostring(e[4]):match('(%d+)')
 end
 return 'guild '..guild.faction..' '..M.guild_talk_step(tools,guild,contact)
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The op guild_look (this client's player; read only).

M.op{name='guild_look',call=function(e,tools)
 local guild=M.guild_by_faction(e[3])
 if not guild then
  error('ui replay script: no guild '..tostring(e[3]))
 end
 local env=tools.env
 local C=tools.C
 local ok,ship=pcall(function() return tostring(C.GetPlayerOccupiedShipID()):match('(%d+)') end)
 local ship_lua=ok and ship and ship~='0' and env.ConvertStringToLuaID(ship) or nil
 local station,how=M.guild_station(env,C,ship_lua,guild)
 local offers={}
 for _,offer in ipairs(M.guild_offers(tools,guild)) do
  offers[#offers+1]=offer.id..':'..row_word(offer.name)..(offer.actor and '' or ':talk')
 end
 local missions={}
 local listed_ok,listed=pcall(tools.missions.missions_now)
 for _,listed_mission in ipairs(listed_ok and type(listed)=='table' and listed or {}) do
  local mission=env.ConvertStringTo64Bit(tostring(listed_mission.id):match('(%d+)') or '0')
  local entry,intro=M.guild_of_mission(env,C,mission,listed_mission.name)
  if entry==guild then
   missions[#missions+1]=row_word(listed_mission.name)..(intro and ':intro' or '')
  end
 end
 return 'guild='..guild.faction..' station='..tostring(station)..'/'..tostring(how)..' money='..tostring(money(env))..
  ' offers='..#offers..(#offers>0 and ' '..table.concat(offers,' ') or '')..' missions='..#missions..
  (#missions>0 and ' '..table.concat(missions,' ') or '')
end}
