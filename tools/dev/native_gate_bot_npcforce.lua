-- The NPC location missions (tools/dev/mission_sweep.py ids gmnpc:<GM>:<N>; MD tools/dev/native_gate_bot_npcforce.xml):
-- the stock jobs an NPC on a station offers in person. X4 makes them when a station's NPC slots are validated near the
-- player: md.NPC_Missions.SelectMission asks one md.GM_<X>.GenerateNPCMission at random; the variant's scene puts a
-- client (a cue actor of the station's owner) in a generic NPC slot of the station, sets its $MissionOfferState
-- 'offering' and makes a conversation offer hidden from the offer lists. A person docks at the station, talks to the
-- client, takes the talk's "Ask for: Job offer" (md/conversations.xml: only while the client offers and the player is on
-- its station, docked counts), and the briefing opens (open_conversation_menu MissionBriefingMenu); its Accept is the
-- menu's SignalObject(client, 'accept', offer) (menu_missionbriefing.lua buttonAccept).
--
-- Op npc_force (canonical: in every client's plan at the same tick, the probe's own call, a fixture like gm_force):
--   {tick,'npc_force',GENERATOR,VARIANT,SLOT}: MD NpcForce asks md.<GENERATOR>.GenerateNPCMission for that variant at
--   the stations nearest slot SLOT's ship, inside that slot's scope (S.slot_signal, as gm_force), so the offer and its
--   client are that player's. A client is placed only where the station's NPC slots are validated (the player near):
--   where the variant can be made but no client was placed, the MD waits for the player to come to that station.
--   Rows (MD): MT_NPC_ASK, MT_NPC_WAIT, MT_NPC result=..., MT_NPC_ACCEPTED, MT_NPC_END value=.
--   The MD names the station and the client to every client's UI (Lua events X4LAN_NpcForce.Wait<k> (the station to
--   come to), .Client<k> and .Station<k> (the offer made), .Gone<k>): M.npc_offers[k], what a person sees (the
--   mission giver standing there), read only.
--
-- Taker npc (X4LAN_MISSION_BOT.taker, order 100; asked while this client's player has no new mission): its own
-- player's open offer (M.npc_offers[own slot], made within M.BOT_NPC_FRESH seconds or already being taken by this bot)
-- is taken as a person takes it, each call one the UI replay captures and replays in this player's scope:
--  1 docked elsewhere: the docked menu's Undock (UndockPlayerShip); not docked at the offer's station: the bot's
--    docking flight (ctx.start_docking: the autopilot, RequestDockAt, X4's docking computer by the DockKit cheat), at
--    most M.BOT_NPC_FLIGHTS flights; no client yet (the MD's wait): docked there, the wait for it
--  2 docked there: the talk (StartConversationFromMenu 'default' with the client, as the comm list starts it); while
--    another player owns the world's one conversation (gate.conversation_owner_status) the taker waits
--  3 its "Ask for: Job offer" choice (SelectDialogOption; the stock text, page 1002 id 12300); none after
--    M.BOT_TRY_READINGS readings: the talk ends (CancelConversation) and the next one asks again, at most
--    M.BOT_NPC_TALKS talks
--  4 the briefing the choice opens, when this client shows it for this client: its own Accept button (buttonAccept);
--    not shown after M.BOT_NPC_BRIEF_READINGS readings: the call that button makes, SignalObject(client, 'accept',
--    offer) on the offer whose actor is the client (the offer lists, when they hold it), then the talk ends
--  5 the mission it makes is the bot's newest mission: the rules play it; none after M.BOT_TRY_READINGS readings (the
--    accept did not take): the talk again.
-- The client's blackboard says how the offer stands: 'accepted' (taken: the mission follows), 'ended' or unreadable
-- for M.BOT_TRY_READINGS readings (gone: the taker stops).
-- Rule npc_leave (order 85: before the hunt and the guidance flight, which cannot fly a docked ship): the job taken, the
-- ship still docked at the client's station and the objective not aboard it: Undock, at most M.BOT_NPC_LEAVES times.
--
-- What ctx.talk_to lacks for this, so the taker talks with the same captured calls itself: (1) its only choices are
-- hand-ins (a ware's name, the stock "Deliver..."), and a talk without one ends after M.BOT_TRY_READINGS readings; a
-- job offer wants the "Ask for: Job offer" choice, then the briefing's Accept; (2) it talks to each person once
-- (state.talked), so a talk that came before the job choice could show is never repeated; (3) it does not dock, and
-- the job choice shows only to a player on the client's station; (4) the bot asked its rules only once a mission
-- existed, and before the accept there is none: takers (native_gate_mission_bot.lua TAKERS) are asked then.
-- Rows: action=npc_... (dock start, undock, wait client, talk start/wait/busy/no_job_choice, ask choice=, brief
-- wait/none, accept menu/signal/wait, accepted, gone, gave_up) and npc_leave_undock_<answer>.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

pcall(ffi.cdef,'typedef uint64_t UniverseID;')
pcall(ffi.cdef,'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);')
pcall(ffi.cdef,'double GetCurrentGameTime(void);')

M.BOT_NPC_SLOTS=16          -- slots whose NPC offers this client hears of (the MD's events name the slot)
M.BOT_NPC_FLIGHTS=3         -- docking flights to the client's station before the taker gives up
M.BOT_NPC_TALKS=4           -- talks without the job choice before the taker gives up
M.BOT_NPC_BRIEF_READINGS=3  -- readings after the job choice without the briefing before the accept by its own call
M.BOT_NPC_LEAVES=3          -- undocks after the job before the ship is left where it is
M.BOT_NPC_FRESH=600         -- seconds of game time: an offer no bot took in that long is left alone (a stale one of
                            -- an earlier test is not flown to)
M.BOT_NPC_OPTIONS=6         -- the talk's six choices (dialogmenu.lua GetDialogOption 1..6)
M.BOT_NPC_JOB_TEXT={1002,12300}   -- md/conversations.xml's "Ask for: Job offer" (section g_askformission)

-- ---------------------------------------------------------------------------------------------------------------------
-- The op.

M.op{name='npc_force',canonical=true,call=function(e,tools)
 local slot=tonumber(e[5]) or 1
 local values={tostring(e[3]),tonumber(e[4]) or 1,tools.slot_lua(slot)}
 local result=tools.session.slot_signal(slot,'x4lan_npc_force',slot,values)
 return result..' '..tostring(e[3])..':'..tostring(e[4])..' slot='..slot
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The offers the MD made, per slot: {client=<Lua ID>, station=<Lua ID>, serial, time (game seconds or nil), done, gone}.

M.npc_offers={}
M.npc_serial=0
-- The game's clock in seconds (read only; the same on every client); a test puts its own here.
M.npc_clock=function()
 return ffi.C.GetCurrentGameTime()
end

local function game_time()
 local ok,now=pcall(M.npc_clock)
 if ok and now~=nil then
  return tonumber(now)
 end
 return nil
end

-- What the MD said of slot k's offer: 'wait' (a new offer to be made at this station once the player comes: no client
-- yet), 'client' (the offer made: its client; the waiting offer's, or a new one), 'station' (where the client stands)
-- or 'gone' (the offer or its mission is over: value why). `now`: the game time, read here when not given.
function M.npc_offered(k,key,value,now)
 local slot=tonumber(k)
 local offer=M.npc_offers[slot]
 if key=='wait' or key=='client' then
  local waiting=key=='client' and offer~=nil and not offer.done and offer.client==nil
  if not waiting then
   M.npc_serial=M.npc_serial+1
   offer={serial=M.npc_serial,time=now or game_time()}
   M.npc_offers[slot]=offer
  end
  if key=='wait' then
   offer.station=value
  else
   offer.client=value
  end
  return
 end
 if not offer then
  return
 end
 if key=='station' then
  offer.station=value
 elseif key=='gone' then
  offer.done=true
  offer.gone=tostring(value)
 end
end

if type(RegisterEvent)=='function' then
 for k=1,M.BOT_NPC_SLOTS do
  RegisterEvent('X4LAN_NpcForce.Wait'..k,function(_,station)
   M.npc_offered(k,'wait',station)
  end)
  RegisterEvent('X4LAN_NpcForce.Client'..k,function(_,client)
   M.npc_offered(k,'client',client)
  end)
  RegisterEvent('X4LAN_NpcForce.Station'..k,function(_,station)
   M.npc_offered(k,'station',station)
  end)
  RegisterEvent('X4LAN_NpcForce.Gone'..k,function(_,why)
   M.npc_offered(k,'gone',why)
  end)
 end
end

-- This client's player's open offer for this bot (ctx.state): not done, and fresh or already this bot's; nil else.
function M.npc_pending(ctx)
 local slot=tonumber(ctx.tools and ctx.tools.own_slot) or 1
 local offer=M.npc_offers[slot]
 if not offer or offer.done or (offer.client==nil and offer.station==nil) then
  return nil
 end
 if offer.bot==ctx.state then
  return offer
 end
 local now=game_time()
 if offer.time and now and now-offer.time>M.BOT_NPC_FRESH then
  return nil
 end
 return offer
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the taker reads (all reads).

local function read_text(ctx,pair)
 if type(ctx.env.ReadText)~='function' then
  return nil
 end
 local ok,text=pcall(ctx.env.ReadText,pair[1],pair[2])
 if ok and type(text)=='string' and text~='' then
  return text
 end
 return nil
end

-- An object's digits from a Lua ID (or from digits).
local function digits_of(ctx,id)
 local ok,digits=pcall(function()
  return ctx.plain(ctx.env.ConvertIDTo64Bit(id))
 end)
 if ok and digits and digits~='0' then
  return digits
 end
 return nil
end

-- The container or station an object is in (digits), nil when there is none or it cannot be read.
local function context_of(ctx,id,class)
 local ok,container=pcall(function()
  return ctx.C.GetContextByClass(ctx.u64(id),class,false)
 end)
 if not ok or container==nil then
  return nil
 end
 local digits=ctx.plain(container)
 if digits=='0' then
  return nil
 end
 return digits
end

-- Where the player's ship is docked (digits; '?' when docked where it cannot be read), nil in space.
local function docked_at(ctx)
 if not ctx.is_docked() then
  return nil
 end
 return context_of(ctx,ctx.ship,'container') or '?'
end

-- How the client's offer stands, as its blackboard says ('offering', 'accepted', 'ended'), nil when unreadable.
local function offer_state(ctx,client)
 if type(ctx.env.GetNPCBlackboard)~='function' then
  return nil
 end
 local ok,value=pcall(ctx.env.GetNPCBlackboard,client,'$MissionOfferState')
 if ok and value~=nil then
  return tostring(value)
 end
 return nil
end

-- The station of the offer: the MD's word, else the client's own context.
local function station_of(ctx,offer,client_digits)
 if offer.station~=nil then
  local digits=digits_of(ctx,offer.station)
  if digits then
   return digits
  end
 end
 if not client_digits then
  return nil
 end
 return context_of(ctx,client_digits,'station')
end

-- Another player's talk is the world's one (presentation/ui/replay/conversation_owner.h: one conversation at a time, its dialog on
-- every client's screen): its owner's slot; nil when the talk is nobody's or this player's, or the gate has no owners.
local function other_talk(ctx)
 local gate=ctx.tools and ctx.tools.gate
 if not (gate and type(gate.conversation_owner_status)=='function') then
  return nil
 end
 local ok,text=pcall(gate.conversation_owner_status)
 local owner=ok and tonumber(tostring(text):match('owner=(%d+)')) or nil
 local own=tonumber(ctx.tools.own_slot) or 1
 if owner and owner~=0 and owner~=own then
  return owner
 end
 return nil
end

-- The talk's "Ask for: Job offer" choice (its index), nil when the talk does not show it.
local function job_choice(ctx)
 local wanted=read_text(ctx,M.BOT_NPC_JOB_TEXT)
 if not wanted or type(ctx.env.GetDialogOption)~='function' then
  return nil
 end
 for i=1,M.BOT_NPC_OPTIONS do
  local ok,text,selectable=pcall(ctx.env.GetDialogOption,i)
  if ok and selectable and tostring(text or '')==wanted then
   return i
  end
 end
 return nil
end

-- The stock briefing of this client's offer, when this client shows it; nil else.
local function briefing(ctx,client_digits)
 local find=ctx.tools and ctx.tools.menu
 if type(find)~='function' then
  return nil
 end
 local ok,menu=pcall(find,'MissionBriefingMenu')
 if not ok or type(menu)~='table' or not menu.shown or not menu.isOffer or type(menu.buttonAccept)~='function' then
  return nil
 end
 local data=menu.missionData or {}
 if data.offeractor==nil or digits_of(ctx,data.offeractor)~=client_digits then
  return nil
 end
 return menu
end

-- The offer whose actor is the client, as this client's offer lists hold it (its ID), nil when they do not.
local function listed_offer(ctx,client_digits)
 local missions=ctx.tools and ctx.tools.missions
 if not (missions and type(missions.offers)=='function') then
  return nil
 end
 local ok,offers=pcall(missions.offers)
 for _,offer in ipairs(ok and type(offers)=='table' and offers or {}) do
  if offer.actor~=nil and digits_of(ctx,offer.actor)==client_digits then
   return offer.id
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the taker does, step by step (each returns the row's action words).

-- A new offer: the taker's counts start again.
local function fresh(state,offer)
 if state.npc_serial==offer.serial then
  return
 end
 state.npc_serial=offer.serial
 state.npc_flights=0
 state.npc_talks=0
 state.npc_talking=false
 state.npc_asked=false
 state.npc_wait=0
 state.npc_lost=0
 state.npc_after_accept=nil
end

local function undock_words(ctx)
 local answer=X4LAN_MISSION_BOT.undock(ctx)
 return answer~=nil and ffi.string(answer) or 'nil'
end

-- Not docked at the client's station: leave the wrong dock, or fly the docking flight there.
local function dock_there(ctx,offer,station,at)
 local state=ctx.state
 state.npc_talking=false
 if at then
  return 'npc undock from='..at..' '..undock_words(ctx)
 end
 if state.npc_flights>=M.BOT_NPC_FLIGHTS then
  offer.done=true
  return 'npc gave_up flights='..state.npc_flights..' station='..station
 end
 state.npc_flights=state.npc_flights+1
 return 'npc '..ctx.start_docking(station)..' station='..station..' flight='..state.npc_flights
end

local function talk_start(ctx,offer,client,client_digits)
 local state=ctx.state
 if state.npc_talks>=M.BOT_NPC_TALKS then
  offer.done=true
  return 'npc gave_up talks='..state.npc_talks
 end
 state.npc_talks=state.npc_talks+1
 state.npc_talking=true
 state.npc_asked=false
 state.npc_wait=0
 ctx.env.StartConversationFromMenu('default',client)
 return 'npc talk start client='..client_digits..' talk='..state.npc_talks
end

local function ask(ctx)
 local state=ctx.state
 local index=job_choice(ctx)
 if index then
  state.npc_asked=true
  state.npc_wait=0
  ctx.env.SelectDialogOption(index)
  return 'npc ask choice='..index
 end
 state.npc_wait=state.npc_wait+1
 if state.npc_wait<M.BOT_TRY_READINGS then
  return 'npc talk wait'
 end
 state.npc_talking=false
 ctx.env.CancelConversation()
 return 'npc talk no_job_choice'
end

-- The briefing's Accept, or after M.BOT_NPC_BRIEF_READINGS readings the call it makes.
local function accept(ctx,client,client_digits,station)
 local state=ctx.state
 local menu=briefing(ctx,client_digits)
 if menu then
  state.npc_talking=false
  state.npc_taken=station
  state.npc_left=false
  state.npc_leaves=0
  state.npc_after_accept=0
  menu.buttonAccept()
  return 'npc accept menu'
 end
 state.npc_wait=state.npc_wait+1
 if state.npc_wait<M.BOT_NPC_BRIEF_READINGS then
  return 'npc brief wait'
 end
 state.npc_talking=false
 local id=listed_offer(ctx,client_digits)
 if not id then
  ctx.env.CancelConversation()
  return 'npc brief none'
 end
 state.npc_taken=station
 state.npc_left=false
 state.npc_leaves=0
 state.npc_after_accept=0
 ctx.env.SignalObject(client,'accept',ctx.env.ConvertStringToLuaID(id))
 ctx.env.CancelConversation()
 return 'npc accept signal offer='..id
end

-- After an accept the offer reads 'offering' until the accept's apply tick: M.BOT_TRY_READINGS readings for the
-- mission to come before the talk is begun again (the accept did not take). Nil when the taker may go on.
local function after_accept(ctx)
 local state=ctx.state
 if state.npc_after_accept==nil then
  return nil
 end
 state.npc_after_accept=state.npc_after_accept+1
 if state.npc_after_accept<=M.BOT_TRY_READINGS then
  return 'npc accept wait'
 end
 state.npc_after_accept=nil
 return nil
end

-- How the client's offer stands: nil while it is offered, else the row's words (taken, gone, or a wait for its state).
local function offer_over(ctx,offer,client,client_digits)
 local state=ctx.state
 local status=offer_state(ctx,client)
 if status=='accepted' then
  offer.done=true
  return 'npc accepted client='..client_digits
 end
 if status~='offering' then
  state.npc_lost=state.npc_lost+1
  if status=='ended' or state.npc_lost>=M.BOT_TRY_READINGS then
   offer.done=true
   return 'npc gone state='..tostring(status)
  end
  return 'npc wait state='..tostring(status)
 end
 state.npc_lost=0
 return nil
end

-- One reading of the taker on this offer. Without a client yet (the MD waits for the player to come to the station):
-- the flight there, and docked the wait for the client.
function M.npc_take(ctx,offer)
 local state=ctx.state
 fresh(state,offer)
 offer.bot=state
 local client=offer.client
 local client_digits=client~=nil and digits_of(ctx,client) or nil
 if client_digits then
  local over=offer_over(ctx,offer,client,client_digits)
  if over then
   return over
  end
 end
 local station=station_of(ctx,offer,client_digits)
 if not station then
  return 'npc no_station client='..tostring(client_digits)
 end
 local at=docked_at(ctx)
 if at~=station then
  return dock_there(ctx,offer,station,at)
 end
 if not client_digits then
  return 'npc wait client station='..station
 end
 local waiting=after_accept(ctx)
 if waiting then
  return waiting
 end
 -- another player talks: its dialog is on this screen too, so neither its choices nor its briefing are this one's; a
 -- start of this player's in the meantime was refused (busy) and does not count
 local busy=other_talk(ctx)
 if busy then
  if state.npc_talking then
   state.npc_talking=false
   state.npc_talks=state.npc_talks-1
  end
  return 'npc talk busy owner='..busy
 end
 if not state.npc_talking then
  return talk_start(ctx,offer,client,client_digits)
 end
 if not state.npc_asked then
  return ask(ctx)
 end
 return accept(ctx,client,client_digits,station)
end

M.taker{name='npc',order=100,
 when=function(ctx)
  if not ctx.has_ship then
   return false
  end
  ctx.npc_offer=M.npc_pending(ctx)
  return ctx.npc_offer~=nil
 end,
 act=function(ctx)
  return M.npc_take(ctx,ctx.npc_offer)
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- After the job: leave the client's station unless the objective is aboard it.

-- The objective's target is the station or aboard it.
local function target_aboard(ctx,station)
 if ctx.kind~='object' then
  return false
 end
 if ctx.target_id==station then
  return true
 end
 return context_of(ctx,ctx.target,'station')==station
end

-- Order 83 (rules table docs/MISSION-BOT-RULES.md): after undock_place (82), whose place objectives' undock comes first,
-- and before the boarding rules (84, 85); it shared 85 with board_operation before the bot integration of 24 Nov.
M.rule{name='npc_leave',order=83,
 when=function(ctx)
  local state=ctx.state
  local station=state and state.npc_taken
  if not station or state.npc_left or not ctx.has_ship then
   return false
  end
  if docked_at(ctx)~=station then
   state.npc_left=true          -- left (or never docked there): the rule is done
   return false
  end
  return not target_aboard(ctx,station)
 end,
 act=function(ctx)
  local state=ctx.state
  state.npc_leaves=(state.npc_leaves or 0)+1
  if state.npc_leaves>=M.BOT_NPC_LEAVES then
   state.npc_left=true
  end
  return 'npc_leave undock '..undock_words(ctx)
 end}
