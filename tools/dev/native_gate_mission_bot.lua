-- The mission bot (tools/dev/mission_sweep.py; script op 'bot' in the plan of the player under test, through
-- K.mission_bot of native_gate_ui_replay_core.lua): it plays this client's player's newest mission (the first one that
-- was not there at the last offers_mark) the way a person does, with a person's calls, each captured as a click is and
-- replayed on every client in this player's scope. It needs no second player: with one client it plays as player 1.
-- While the player has no new mission, a taker (TAKERS below) may take an offer in person first (an NPC's job on a
-- station: tools/dev/native_gate_bot_npcforce.lua); the mission that follows is played as any other.
--
-- Every EVERY ticks it reads what the mission asks for: the mission's type words (GetMissionDetails: main type and
-- subtype, e.g. destroy, deliver, restock, drop, intelligence, find, transport, escort, patrol), the objective's text,
-- progress and first target (class, hostility, distance, sector), and the wares the mission wants (the map's
-- GetMissionDeliveryWares, the briefing's ware of each objective step). Then the first RULE whose `when` holds answers.
-- The built-in rules (at the end of this file), in their order:
--  place    100  a target that is a sector, zone or nothing (an objective at a place): the player's autopilot to the
--                guidance (Shift+A, ToggleAutoPilot), asked again while it stands still and the objective has not
--                moved on; there, for a deploy, coverage or resource mission: the deployables are launched kind after
--                kind (satellite, advanced satellite, nav beacon, resource probe, mines, laser towers) until the
--                objective's progress moves
--  undock   200  docked at another station than the target: undock
--  approach 300  far from the target (or a ship to escort): the autopilot to it (it follows)
--  fight    400  a ship or station to fight (hostile, or a destroy/fight/rescue/patrol mission): close in by the throttle
--                keys, target and guns
--  scan     500  a ship or station of an intelligence or scan mission: scan mode and the scan's start
--  npc      600  a person: talk, and the hand-in choice
--  station  700  a station of a delivery, restock or transport mission: docking (K.dock_fly, the proven docking
--                flight); docked, wares the mission wants are sold to the station from the trade list (the docked trade
--                computer's call), and items for a person are handed over in the conversation's "give items" choice
--                (the stock choice whose text names the ware, or the stock "Deliver..." list)
--  near     900  anything else in reach: wait for the mission's next step
-- Two of them are replaced in place, by name and at their order: place by native_gate_bot_deploy.lua (its wrapper
-- launches nothing on a find or fly-to that is no resource find) and undock by native_gate_bot_dock.lua.
-- No rule: 'wait' (the player has no ship).
-- THE RULES TABLE: docs/MISSION-BOT-RULES.md lists every rule and reader of every file with its order, the situation
-- it owns and what it steps aside for (tests/test_mission_bot_integration.py holds it to the registry).
-- Feedback: a way that leaves the progress where it was after M.BOT_TRY_READINGS readings is followed by the next.
--
-- Cheats (the user allows health, credits and items): the bot raises them as a person's UI events (captured, applied
-- on every client in this player's scope): MD DockKit (X4's docking computer), Stock (deployables) and BotGive (the
-- wares or items the mission wants). The session's god and wallet ops are canonical ops of the plan.
--
-- Rows: UI_REPLAY_SCRIPT op=bot result=MT_BOT ... (what it read and did, once per change and every tenth reading),
-- MT_BOT dock ... (the docking flight's rows), and the give/launch/sell/talk words in each row's action.
--
-- ADDING A READER (fields many rules need, read once per reading): see READERS below; the same file convention.
-- ADDING A TAKER (an offer the player takes in person before it is a mission): see TAKERS below; the same convention.
-- ADDING A BEHAVIOUR (so that many people can add behaviours at once without touching the same lines): a new file
-- tools/dev/native_gate_bot_<name>.lua, with its tests in a new tests/test_mission_bot_<name>.py that builds on
-- tests/mission_bot_harness.py (bot(extra_lua, **world), calls(g, prefix); tests/test_mission_bot_hunt.py is an
-- example). The rule file only calls
--     X4LAN_MISSION_BOT.rule{name='<name>', order=<number>, when=function(ctx) ... end, act=function(ctx) ... end}
-- Every such file in tools/dev ships in the overlays by itself (native_gate_defaults.BOT_FILES: a sorted glob, loaded
-- after this module and before the probe). Rules run by order, then name; the first whose when(ctx) is true answers
-- with act(ctx), which returns the action text of the row (words separated by blanks; the row joins them with _). A
-- rule with the name of an earlier one replaces it (a built-in can be replaced from its own file). Pick an order
-- between the built-ins' to say where the new behaviour wins: e.g. 350 runs after approach and before fight.
-- Look the situation up in the rules table first: each has one owner, and the other rules step aside by their
-- when(); two rules of one order must never hold in the same reading (their names decide no tie).
-- when(ctx) only reads; act(ctx) acts. Every world-changing call must be a call a person's UI makes (the UI replay
-- captures it and every client applies it in this player's scope); cheats only through canonical ops of the plan or
-- the MD cues the existing cheats use (ctx.cheat). Keep per-mission state in ctx.state (one table per bot, kept from
-- reading to reading; give your fields a prefix of the rule's name).
--
-- ctx, one per reading (read only):
--   state            the bot's own table (as above)
--   tools, C, env    the script tools, ffi.C with the bot's declarations, the Lua globals
--   M                this module (its M.BOT_* settings and word sets)
--   tick, readings   the bot's tick and its reading count
--   mission          {id=<digits>, raw=<the list's id>, name=<the mission's name>}
--   mid, mission_lua the mission as the FFI takes it (UniverseID) and as a Lua ID
--   details          GetMissionDetails' answers for it (index 6 main type, 7 subtype)
--   maintype, subtype, words (the set of type words: words.destroy == true ...)
--   text             the objective's text; current, maximum, progress ('current/maximum'), num_targets
--   wares            {ware, amount, inventory} the mission wants; given: the give cheat's words this reading (or nil;
--                    the gift comes after the readers, and none while a reader set give_skip)
--   target           the objective's target (UniverseID, 0 for none); target_id (digits); class ('none' for none)
--   ship, has_ship   the player's own ship (UniverseID) and whether it has one
--   kind             'place' (a place or no target), 'object' (a target object), 'none' (no ship)
-- for kind 'object' also:
--   target_lua       the target as a Lua ID
--   lookup_ok        the target's sector and hostility could be read; target_sector, own_sector, enemy
--   same_sector      both in one sector; distance (metres, -1 in another sector)
--   hostile, fight   it is to be shot (hostile, a mine of a guard mission, or a fight mission)
--   follow           a ship to escort, or to scan while it is followed
--   dock_wanted      a station of a hand-in or transport mission; range (metres) and near (within it, or docked_here)
--   docked_here      the ship is docked where the target is: the target is the dock, or aboard it (not a fight)
-- helpers (functions): plain(id), u64(id), lua_id(id), word(text), any(words, set), own_ship(), class_of(id),
--   is_docked(), cheat(control, values), guns(on), tap(key[, ticks]) (a key of the replay set, held M.BOT_TAP ticks
--   or the ticks given), brake() (one decelerate tap that takes back one of close_in's), close_in(target_lua,
--   distance), settle(), fly_guidance(text, deploying), deploy(words, progress), give(wares), start_docking(station),
--   sell(station, wares), talk_to(people, wares), talking_with(digits) (a talk with this person under way: TALKERS)
-- For every file: M.reading(ctx) (a reading built this ctx), M.read_object(ctx), M.wanted_wares(C, env, mid,
--   mission_lua, left), M.container_of(C, id). When the bot stops, a per-tick work in ctx.state.docker gets its
--   release() and every STOPPER is called.
X4LAN_MISSION_BOT={}
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')
-- The bot's undock, as a person undocks: the dock menu's own Undock button (menu_docked.lua buttonUndock: it closes the
-- menu, then X4's UndockPlayerShip(false)) when that menu is on this client's screen; the bare call only without it.
-- M.BOT_UNDOCK_WAY 'call' always makes the bare call (the stop 155 check of 1 Dec 2026 compares the two ways). The
-- answer is the call's (const char*), 'granted_button' for the button (the button's own call answers nobody); M.undock_way
-- names the way of the last undock for the rows.
M.BOT_UNDOCK_WAY='button'
function M.undock(ctx)
 local tools=ctx and ctx.tools
 local menu=M.BOT_UNDOCK_WAY=='button' and tools and type(tools.menu)=='function' and tools.menu('DockedMenu')
 if menu and menu.shown and type(menu.buttonUndock)=='function' then
  M.undock_way='button'
  menu.buttonUndock()
  return ffi.cast('const char*','granted_button')
 end
 M.undock_way='call'
 return ctx.C.UndockPlayerShip(false)
end

M.BOT_DEPLOYABLES={
 {kind='satellite',macro='eq_arg_satellite_01_macro'},
 {kind='satellite',macro='eq_arg_satellite_02_macro'},
 {kind='navbeacon',macro='env_deco_nav_beacon_t1_macro'},
 {kind='probe',macro='eq_arg_resourceprobe_01_macro'},
 {kind='mine',macro='weapon_gen_mine_01_macro'},
 {kind='mine',macro='weapon_gen_mine_02_macro'},
 {kind='mine',macro='weapon_gen_mine_03_macro'},
 {kind='lasertower',macro='ship_gen_xs_lasertower_01_a_macro'},
 {kind='lasertower',macro='ship_gen_s_lasertower_01_a_macro'},
}
M.BOT_LAUNCH_CALLS={satellite='LaunchSatellite',navbeacon='LaunchNavBeacon',probe='LaunchResourceProbe',
 mine='LaunchMine',lasertower='LaunchLaserTower'}
-- The kind a mission type tries first (an intelligence mission at a place wants coverage: satellites; find: probes).
M.BOT_FIRST_KIND={intelligence='satellite',find='probe'}
M.BOT_STOCK_AMOUNT=5        -- deployables of each macro the cheat puts on the ship
M.BOT_GIVE_SPARE=2          -- wares given beyond what the objective counts
M.BOT_GIVE_DEFAULT=10       -- wares given when the objective counts nothing
M.BOT_TRY_READINGS=3        -- readings after a try before the next way is tried
M.BOT_FIGHT_RANGE=2500      -- metres: near enough to fight a ship (closer by the throttle keys: close_in)
M.BOT_CLOSE=400             -- metres: close enough for the guns on a small target
M.BOT_PASSED=1200           -- metres: passed by this much, the autopilot turns the ship back
M.BOT_RECEDE=50             -- metres more than at the last reading: falling behind
M.BOT_TAPS=6                -- accelerate taps at most (each M.BOT_TAP ticks long)
M.BOT_TAP=6
M.BOT_NEAR_RANGE=1500       -- metres: near enough for anything else
M.BOT_STATION_RANGE=6000    -- metres from a station's centre: near it (X4's autopilot stops at its safe distance)
M.BOT_DOCK_RANGE=9000       -- metres: within X4's range for a docking request
M.BOT_GUIDANCE_AGAIN=6      -- readings standing still before the guidance autopilot is asked again
M.BOT_DOCK_LIMIT=9000       -- ticks the docking flight may take (5 minutes)
M.BOT_ROW_EVERY=10          -- readings between two rows that say the same
-- Row words that change at (nearly) every reading and are no change of their own: a row with only these changed is
-- not written (BOT_ROW_EVERY still writes one now and then). A reader adds its own words here.
M.BOT_ROW_VOLATILE={distance=true}
M.BOT_KEY_ACCELERATE=13     -- the input states of the throttle keys (accelerate, decelerate)
M.BOT_KEY_DECELERATE=14
-- Missions whose targets are to be shot whoever owns them, and missions where only hostile targets and mines are
-- (a patrol's station, the ship to rescue and the one to protect are not).
M.BOT_FIGHT_WORDS={destroy=true,fight=true,kill=true}
M.BOT_GUARD_WORDS={rescue=true,patrol=true,protect=true}
M.BOT_SCAN_WORDS={intelligence=true,scan=true}
M.BOT_FOLLOW_WORDS={escort=true}
M.BOT_DEPLOY_WORDS={drop=true,intelligence=true,find=true,coverage=true}
M.BOT_HANDIN_WORDS={deliver=true,restock=true,trade=true}
M.BOT_DOCK_WORDS={deliver=true,restock=true,trade=true,transport=true}
M.BOT_PLACE_CLASSES={sector=true,zone=true,cluster=true,galaxy=true}
M.BOT_FIGHT_CLASSES={ship=true,station=true,object=true,satellite=true,mine=true,asteroid=true,lockbox=true}
M.BOT_CLASSES={'npc','station','ship','gate','highwayentrygate','asteroid','collectable','lockbox','satellite','mine',
 'object','zone','sector','cluster','galaxy'}
M.BOT_CDEFS={'typedef uint64_t UniverseID;','typedef uint64_t MissionID;',
 'typedef struct { const char* objectiveText; float timeout; const char* progressname; uint32_t curProgress; uint32_t maxProgress; size_t numTargets; } MissionObjective2;',
 'typedef struct { const char* wareid; uint32_t amount; } UIWareAmount;',
 'typedef struct { UniverseID target; UIWareAmount* wares; uint32_t numwares; } MissionWareDeliveryInfo;',
 'MissionObjective2 GetMissionIDObjective2(uint64_t missionid);','UniverseID GetMissionIDObjectiveTarget(uint64_t missionid, size_t targetIndex);',
 'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
 'uint32_t GetNumMissionDeliveryWares(MissionID missionid);','void GetMissionDeliveryWares(MissionWareDeliveryInfo* result, MissionID missionid);',
 'float GetDistanceBetween(UniverseID component1id, UniverseID component2id);','bool SetActiveMission(MissionID missionid);',
 'UniverseID GetPlayerOccupiedShipID(void);','UniverseID GetPlayerID(void);','bool IsAutoPilotActive(void);','bool ToggleAutoPilot(bool checkonly);',
 'bool IsComponentClass(UniverseID componentid, const char* classname);','bool SetSofttarget(UniverseID componentid, const char*const connectionname);',
 'void StartPlayerActivity(const char* activityid);','void StopPlayerActivity(const char* activityid);',
 'bool RequestDockAt(UniverseID containerid, bool checkonly);','const char* UndockPlayerShip(bool checkonly);',
 'void LaunchSatellite(UniverseID defensibleid, const char* satellitemacroname);','void LaunchNavBeacon(UniverseID defensibleid, const char* navbeaconmacroname);',
 'void LaunchResourceProbe(UniverseID defensibleid, const char* resourceprobemacroname);','void LaunchMine(UniverseID defensibleid, const char* minemacroname);',
 'void LaunchLaserTower(UniverseID defensibleid, const char* lasertowermacroname);'}

-- ---------------------------------------------------------------------------------------------------------------------
-- The rules.

M.rules={}

-- Registers a rule: {name=<text>, order=<number>, when=function(ctx), act=function(ctx)}; a rule of the same name
-- before it is replaced.
function M.rule(spec)
 assert(type(spec)=='table','mission bot rule: a table')
 assert(type(spec.name)=='string' and spec.name~='','mission bot rule: a name')
 assert(type(spec.order)=='number','mission bot rule '..spec.name..': an order (a number)')
 assert(type(spec.when)=='function','mission bot rule '..spec.name..': a when function')
 assert(type(spec.act)=='function','mission bot rule '..spec.name..': an act function')
 for index=#M.rules,1,-1 do
  if M.rules[index].name==spec.name then
   table.remove(M.rules,index)
  end
 end
 M.rules[#M.rules+1]={name=spec.name,order=spec.order,when=spec.when,act=spec.act}
 return spec.name
end

-- READERS: a reader adds fields to ctx before the rules are asked, so that what many rules need is read once and in one
-- place (the objective's action type, the nearest hostile, the wares at hand ...). A file of its own, as a rule:
--     X4LAN_MISSION_BOT.reader{name='<name>', order=<number>, read=function(ctx) ... end}
-- Readers run by order, then name, every reading, after the built-in fields; read(ctx) only reads (X4's state, the
-- mission's) and writes ctx fields (named with the reader's name as a prefix: ctx.<name>_...), and ctx.give_skip to
-- keep the module's gift back this reading. It may keep its own bookkeeping from reading to reading in
-- ctx.state.<name>_* (a kill seen, the protected object), whichever rule answers. On a ctx no reading built
-- (M.reading(ctx) false) it leaves its fields at their defaults. A reader that raises is skipped for that reading and
-- named in the row (reader_error=<name>). A later reader of the same name replaces it.
M.readers={}
function M.reader(spec)
 assert(type(spec)=='table','mission bot reader: a table')
 assert(type(spec.name)=='string' and spec.name~='','mission bot reader: a name')
 assert(type(spec.order)=='number','mission bot reader '..spec.name..': an order (a number)')
 assert(type(spec.read)=='function','mission bot reader '..spec.name..': a read function')
 for index=#M.readers,1,-1 do
  if M.readers[index].name==spec.name then
   table.remove(M.readers,index)
  end
 end
 M.readers[#M.readers+1]={name=spec.name,order=spec.order,read=spec.read}
 return spec.name
end
-- Whether ctx is one a reading built (the bot's state, its mission, ffi.C, the Lua globals, the script tools and the
-- helpers): a reader leaves its fields at their defaults on any other table (a rule list asked with a bare one, as
-- the registry's tests do).
function M.reading(ctx)
 if type(ctx)~='table' then
  return false
 end
 if type(ctx.state)~='table' or type(ctx.mission)~='table' or type(ctx.tools)~='table' then
  return false
 end
 return ctx.C~=nil and ctx.env~=nil and type(ctx.lua_id)=='function' and type(ctx.plain)=='function'
end

-- Every reader on ctx, in order; the names of those that raised.
function M.read_all(ctx)
 local list={}
 for index,reader in ipairs(M.readers) do
  list[index]=reader
 end
 table.sort(list,function(first,second)
  if first.order~=second.order then
   return first.order<second.order
  end
  return first.name<second.name
 end)
 local failed={}
 for _,reader in ipairs(list) do
  local ok=pcall(reader.read,ctx)
  if not ok then
   failed[#failed+1]=reader.name
  end
 end
 return failed
end

-- TALKERS: a rule that opens talks of its own (its own StartConversationFromMenu: the talk driver, the passenger, the
-- hand-in, the walk on foot ...) says with whom its talk is under way, so that every rule can ask ctx.talking_with(id)
-- before it calls, docks or leaves (a file of its own, as a rule):
--     X4LAN_MISSION_BOT.talker{name='<name>', with=function(ctx) return <the person's digits, or nil> end}
-- The built-in talk (ctx.talk_to, B.talk_npc) counts without one. A later talker of the same name replaces it.
M.talkers={}
function M.talker(spec)
 assert(type(spec)=='table','mission bot talker: a table')
 assert(type(spec.name)=='string' and spec.name~='','mission bot talker: a name')
 assert(type(spec.with)=='function','mission bot talker '..spec.name..': a with function')
 for index=#M.talkers,1,-1 do
  if M.talkers[index].name==spec.name then
   table.remove(M.talkers,index)
  end
 end
 M.talkers[#M.talkers+1]={name=spec.name,with=spec.with}
 return spec.name
end

-- Whether a talk with this person (digits) is under way: the built-in talk's, or a talker's. A talker that raises
-- counts as no talk.
function M.talking_with(ctx,digits)
 local state=ctx.state
 if type(state)=='table' and state.talk_npc~=nil and tostring(state.talk_npc)==digits then
  return true
 end
 for _,talker in ipairs(M.talkers) do
  local ok,person=pcall(talker.with,ctx)
  if ok and person~=nil and tostring(person)==digits then
   return true
  end
 end
 return false
end

-- STOPPERS: what a rule holds beyond the bot's own key slot and per-tick work (a magnet state, a trigger) is let go
-- when the bot ends (its stop(), at the end of the drive window), by a stopper of its file:
--     X4LAN_MISSION_BOT.stopper{name='<name>', stop=function(state, tools) ... end}
-- state is the bot's table (ctx.state), tools the script tools. A later stopper of the same name replaces it; one that
-- raises is skipped.
M.stoppers={}
function M.stopper(spec)
 assert(type(spec)=='table','mission bot stopper: a table')
 assert(type(spec.name)=='string' and spec.name~='','mission bot stopper: a name')
 assert(type(spec.stop)=='function','mission bot stopper '..spec.name..': a stop function')
 for index=#M.stoppers,1,-1 do
  if M.stoppers[index].name==spec.name then
   table.remove(M.stoppers,index)
  end
 end
 M.stoppers[#M.stoppers+1]={name=spec.name,stop=spec.stop}
 return spec.name
end

-- OPS: a script op of a file of its own, for the plans the sweep writes (fixtures: a relation, an MD signal, a
-- world setup ...), so that no edit of the replay core's op list is needed:
--     X4LAN_MISSION_BOT.op{name='<op>', canonical=<true: in every client's plan at the same tick, the probe's own
--                         call (a fixture); false: this client's player's call, captured as a click is>,
--                         scoped=<true: in the presentation scope, as a person's click>,
--                         call=function(e, tools) ... return 'result text' end}
-- e is the plan entry {tick, op, args...}; tools the script tools (tools.env, tools.C, tools.gate, tools.slot_lua(k),
-- tools.session.slot_signal(k, name, value, extra) for a signal inside slot k's scope). A canonical op changes the world
-- only through MD (AddUITriggeredEvent to a cue of its own MD file, or slot_signal), never directly.
M.ops={}
function M.op(spec)
 assert(type(spec)=='table' and type(spec.name)=='string' and spec.name~='','mission bot op: a table with a name')
 assert(type(spec.call)=='function','mission bot op '..spec.name..': a call function')
 M.ops[spec.name]={name=spec.name,canonical=spec.canonical and true or nil,scoped=spec.scoped and true or nil,call=spec.call}
 return spec.name
end

-- TAKERS: an offer the player takes in person before it is a mission (an NPC's job on a station: fly there, dock, talk,
-- the briefing's Accept). The rules are asked once the player has a new mission; while it has none, the takers are. A
-- file of its own, as a rule:
--     X4LAN_MISSION_BOT.taker{name='<name>', order=<number>, when=function(ctx) ... end, act=function(ctx) ... end}
-- ctx as a rule's without the mission's fields: kind 'offer', ship and has_ship, the bot's state and its helpers. The
-- first taker by order, then name, whose when(ctx) holds answers with act(ctx), on a rule's terms (when only reads;
-- act makes a person's calls, captured). Its row: MT_BOT take=<name> action=<words>, once per change and every tenth
-- reading. None holds: the bot waits for a mission as before. A later taker of the same name replaces it.
M.takers={}
function M.taker(spec)
 assert(type(spec)=='table','mission bot taker: a table')
 assert(type(spec.name)=='string' and spec.name~='','mission bot taker: a name')
 assert(type(spec.order)=='number','mission bot taker '..spec.name..': an order (a number)')
 assert(type(spec.when)=='function','mission bot taker '..spec.name..': a when function')
 assert(type(spec.act)=='function','mission bot taker '..spec.name..': an act function')
 for index=#M.takers,1,-1 do
  if M.takers[index].name==spec.name then
   table.remove(M.takers,index)
  end
 end
 M.takers[#M.takers+1]={name=spec.name,order=spec.order,when=spec.when,act=spec.act}
 return spec.name
end

-- The first taker whose when(ctx) holds, by order then name; nil when none does.
function M.choose_taker(ctx)
 local list={}
 for index,taker in ipairs(M.takers) do
  list[index]=taker
 end
 table.sort(list,function(first,second)
  if first.order~=second.order then
   return first.order<second.order
  end
  return first.name<second.name
 end)
 for _,taker in ipairs(list) do
  if taker.when(ctx) then
   return taker
  end
 end
 return nil
end

-- The rules in the order they are asked: by order, then by name.
function M.ordered()
 local list={}
 for index,rule in ipairs(M.rules) do
  list[index]=rule
 end
 table.sort(list,function(first,second)
  if first.order~=second.order then
   return first.order<second.order
  end
  return first.name<second.name
 end)
 return list
end

-- The first rule whose when(ctx) holds; nil when none does.
function M.choose(ctx)
 for _,rule in ipairs(M.ordered()) do
  if rule.when(ctx) then
   return rule
  end
 end
 return nil
end

-- The words of a mission's types, as a set: {deliver=true, generic=true, ...}.
function M.type_words(maintype,subtype)
 local words={}
 for word in (tostring(maintype)..' '..tostring(subtype)):gmatch('[%a_]+') do
  words[word:lower()]=true
 end
 return words
end

-- Whether any of the words is in the wanted set (none: a bare ctx without words has no word).
function M.any(words,wanted)
 if type(words)~='table' or type(wanted)~='table' then
  return false
 end
 for word in pairs(words) do
  if wanted[word] then
   return true
  end
 end
 return false
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The reading's parts that other files read the same way (the thread driver reads its submissions with them).

-- The container an object (a UniverseID) is in or docked at, as decimal digits (GetContextByClass, the docked menu's
-- read); nil when X4 does not say.
function M.container_of(C,id)
 local ok,container=pcall(function()
  return C.GetContextByClass(id,'container',false)
 end)
 if not ok or container==nil then
  return nil
 end
 local digits=tostring(container):match('(%d+)')
 if digits==nil or digits=='0' then
  return nil
 end
 return digits
end

-- What the mission wants handed in: {ware, amount, inventory} from the map's list and the briefing's steps.
function M.wanted_wares(C,env,mid,mission_lua,progress_left)
 local out={}
 local seen={}
 local function add(ware,amount)
  if seen[ware] then
   return
  end
  local ok,transport=pcall(env.GetWareData,ware,'transport')
  if not ok or transport==nil then
   return
  end
  seen[ware]=true
  out[#out+1]={ware=ware,amount=amount,inventory=transport=='inventory'}
 end
 local read,count=pcall(function()
  return C.GetNumMissionDeliveryWares(mid)
 end)
 count=read and tonumber(count) or 0
 if count>0 then
  local info=ffi.new('MissionWareDeliveryInfo[1]')
  local wares=ffi.new('UIWareAmount[?]',count)
  info[0].numwares=count
  info[0].wares=wares
  C.GetMissionDeliveryWares(info,mid)
  for i=0,tonumber(info[0].numwares)-1 do
   add(ffi.string(info[0].wares[i].wareid),tonumber(info[0].wares[i].amount))
  end
 end
 if env.GetMissionObjectiveEncyclopediaReference then
  for step=1,10 do
   local ok,library,item=pcall(env.GetMissionObjectiveEncyclopediaReference,mission_lua,step)
   if ok and library and library~='Galaxy' and library~='Blueprints' and type(item)=='string' then
    add(item,progress_left>0 and progress_left or M.BOT_GIVE_DEFAULT)
   end
  end
 end
 return out
end

-- Whether the ship is docked where the target is: the target is the dock, or is aboard it (a person on the station, a
-- module, a ship docked there). Not for a target to fight (ctx.fight is read first).
local function docked_where_target(ctx)
 if ctx.fight or not ctx.is_docked() then
  return false
 end
 local dock=M.container_of(ctx.C,ctx.ship)
 if dock==nil then
  return false
 end
 return ctx.target_id==dock or M.container_of(ctx.C,ctx.target)==dock
end

-- What the bot reads about its target object: sector, hostility, distance and what the mission's words make of it.
-- Near: within the range of what it is, or docked where it is (ctx.docked_here: a person aboard the dock is reached the
-- way a person reaches them there, on foot or by comm, never by the autopilot). Returns the row's target words.
function M.read_object(ctx)
 local env=ctx.env
 local ship=ctx.ship
 local target=ctx.target
 local class=ctx.class
 local words=ctx.words
 local target_lua=ctx.lua_id(target)
 local ok,target_sector,enemy=pcall(env.GetComponentData,target_lua,'sector','isenemy')
 local ok2,own_sector=pcall(env.GetComponentData,ctx.lua_id(ship),'sector')
 local same=ok and ok2 and tostring(target_sector)==tostring(own_sector)
 local distance=same and ctx.C.GetDistanceBetween(ship,target) or -1
 local hostile=(ok and enemy==true) or (class=='mine' and M.any(words,M.BOT_GUARD_WORDS))
 local fight=hostile or M.any(words,M.BOT_FIGHT_WORDS)
 local scanning=M.any(words,M.BOT_SCAN_WORDS) and not fight
 local follow=class=='ship' and (words.escort or scanning) and true or false
 local dock_wanted=class=='station' and not fight and (M.any(words,M.BOT_DOCK_WORDS) or #ctx.wares>0)
 local range=fight and M.BOT_FIGHT_RANGE or M.BOT_NEAR_RANGE
 if class=='station' then
  range=math.max(range,M.BOT_STATION_RANGE)
 end
 if dock_wanted then
  range=M.BOT_DOCK_RANGE
 end
 ctx.target_lua=target_lua
 ctx.lookup_ok=ok
 ctx.target_sector=target_sector
 ctx.enemy=enemy
 ctx.own_sector=own_sector
 ctx.same_sector=same
 ctx.distance=distance
 ctx.hostile=hostile
 ctx.fight=fight
 ctx.follow=follow
 ctx.dock_wanted=dock_wanted
 ctx.range=range
 ctx.docked_here=docked_where_target(ctx)
 ctx.near=(same and distance>=0 and distance<range) or ctx.docked_here
 local place=ok2 and own_sector or '?'
 return 'target='..ctx.plain(target)..'/'..class..' enemy='..tostring(ok and enemy)..' distance='..
  math.floor(distance)..' at='..ctx.word(place)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The bot: its state, its helpers, a reading, a tick.

function M.make(tools,every)
 every=math.max(10,tonumber(every) or 60)
 local C=tools.C
 local env=tools.env
 for _,line in ipairs(M.BOT_CDEFS) do
  pcall(ffi.cdef,line)
 end
 local B={had=nil,last='',fire=false,scan=false,follow=nil,target=nil,steps=0,
  kit=false,given={},stocked=false,tried=0,try_progress=nil,try_readings=0,launched=nil,working=nil,
  guidance_at=nil,guidance_progress=nil,docker=nil,dock_station=nil,docked_at=nil,sold={},talked={},
  talk_npc=nil,talk_wait=0}

 -- an ID's decimal digits: from a 64-bit cdata's text ('123ULL') and from the mission list's ids ('ID: 123', live 23 Nov:
 -- the whole text made no Lua ID, so the mission's type was never read)
 local function plain(id)
  return tostring(id):match('(%d+)') or '0'
 end
 -- an ID as X4's FFI takes it, from decimal text or a 64-bit cdata (whose text ends in ULL)
 local function u64(id)
  return ffi.new('UniverseID',env.ConvertStringTo64Bit(plain(id)))
 end
 local function lua_id(id)
  return env.ConvertStringToLuaID(plain(id))
 end
 local function word(v)
  return (tostring(v):gsub('%s+','_'))
 end
 -- The newest mission, not an upkeep one when there is another: X4 makes an upkeep mission (Acquire Captain, a ship
 -- without its crew) by itself whenever it likes, and a player 2's appeared between the sweep's mark and its accept (live
 -- 1 Dec 2026, GM_GetExactCrew:1: the bot played Acquire Captain, not Pilots Wanted).
 local function newest()
  local first
  for _,m in ipairs(tools.missions.missions_now()) do
   if not (tools.missions.before or {})[m.id] then
    if m.maintype~='upkeep' then
     return m
    end
    first=first or m
   end
  end
  return first
 end
 local function guns(on)
  if B.fire~=on then
   B.fire=on
   tools.gate.pilot_aim_script(on and 2 or 0,0,0,1000,on and 1 or 0)
  end
 end
 local function class_of(id)
  for _,class in ipairs(M.BOT_CLASSES) do
   if C.IsComponentClass(id,class) then
    return class
   end
  end
  return '?'
 end
 local function own_ship()
  return C.GetPlayerOccupiedShipID()
 end
 local function cheat(control,values)
  env.AddUITriggeredEvent('X4LAN_UiReplay',control,values)
 end
 local function is_docked()
  local ship=own_ship()
  if tonumber(ship)==0 then
   return false
  end
  return env.GetComponentData(lua_id(ship),'isdocked') and true or false
 end

 -- The cheat for the wares the mission wants: once per ware, a little more than the objective still counts.
 local function give(wares)
  local parts={}
  for _,w in ipairs(wares) do
   if not B.given[w.ware] then
    B.given[w.ware]=true
    local amount=w.amount+M.BOT_GIVE_SPARE
    cheat('BotGive',{ship=lua_id(own_ship()),ware=w.ware,amount=amount,inventory=w.inventory})
    parts[#parts+1]='give '..w.ware..'='..amount..(w.inventory and ' item' or ' cargo')
   end
  end
  return #parts>0 and table.concat(parts,' ') or nil
 end

 -- A try that leaves the progress where it was for M.BOT_TRY_READINGS readings makes room for the next way.
 local function try_due(progress)
  if B.try_progress~=progress then
   B.try_progress=progress
   B.try_readings=0
   if B.launched then
    B.working=B.launched      -- the last launch moved the progress: that kind again
   end
   return B.tried==0 or B.working~=nil
  end
  B.try_readings=B.try_readings+1
  return B.try_readings>=M.BOT_TRY_READINGS
 end

 -- The deployables, kind after kind (the mission type's first kind first), one launch per due try.
 local function deploy(words,progress)
  if not B.stocked then
   B.stocked=true
   local ship=lua_id(own_ship())
   for _,d in ipairs(M.BOT_DEPLOYABLES) do
    cheat('Stock',{ship=ship,macro=d.macro,amount=M.BOT_STOCK_AMOUNT})
   end
   return 'stock deployables='..#M.BOT_DEPLOYABLES
  end
  if not try_due(progress) then
   return 'deployed wait'
  end
  local order={}
  local first
  for word in pairs(words) do
   first=first or M.BOT_FIRST_KIND[word]
  end
  for _,d in ipairs(M.BOT_DEPLOYABLES) do
   if d.kind==first then
    order[#order+1]=d
   end
  end
  for _,d in ipairs(M.BOT_DEPLOYABLES) do
   if d.kind~=first then
    order[#order+1]=d
   end
  end
  B.tried=B.tried+1
  local d=B.working or order[((B.tried-1)%#order)+1]
  B.working=nil
  B.launched=d
  B.try_readings=0
  C[M.BOT_LAUNCH_CALLS[d.kind]](own_ship(),d.macro)
  return 'launch '..d.kind..' '..d.macro..' try='..B.tried
 end

 -- The autopilot to the guidance (Shift+A) for a new objective step (its text, or a key the rule gives), and again
 -- while the ship stands there and the step has not moved on (not while it deploys at the place: deploying is what
 -- it came for). The key is the mission's: the same text in the next mission is a new step.
 local function fly_guidance(text,deploying)
  local key=tostring(B.had)..'|'..tostring(text)
  if C.IsAutoPilotActive() then
   return 'guidance flying'
  end
  if B.guidance_at==nil or B.guidance_progress~=key then
   B.guidance_at=0
   B.guidance_progress=key
   C.ToggleAutoPilot(false)
   return 'guidance autopilot'
  end
  B.guidance_at=B.guidance_at+1
  if not deploying and B.guidance_at%M.BOT_GUIDANCE_AGAIN==0 then
   C.ToggleAutoPilot(false)
   return 'guidance again'
  end
  return 'guidance arrived'
 end

 -- K.dock_fly on a mission's station (a runtime ID, not a saved one): the same flight, read through this proxy.
 local function docking_tools()
  local proxy=setmetatable({},{__index=tools})
  proxy.saved_lua=function(id)
   return lua_id(id)
  end
  proxy.saved_id=function(id)
   return u64(id)
  end
  proxy.dock_state=function(id)
   local ship=own_ship()
   local state={docked=is_docked()}
   local ok,ship_sector=pcall(env.GetComponentData,lua_id(ship),'sectorid')
   local ok2,station_sector=pcall(env.GetComponentData,lua_id(id),'sectorid')
   if ok and ok2 and tostring(ship_sector)==tostring(station_sector) then
    state.distance=C.GetDistanceBetween(ship,u64(id))
   end
   return state
  end
  return proxy
 end
 local function start_docking(station)
  -- the docking flight of the UI replay core (native_gate_ui_replay_core.lua), looked up when it is needed
  local core=X4LAN_UI_REPLAY_CORE
  B.docker=core.dock_fly(docking_tools(),station,M.BOT_DOCK_LIMIT,nil,true,true)
  B.dock_station=station
  B.dock_i=0
  B.docked_at=nil
  if not B.kit then
   B.kit=true
   cheat('DockKit',{ship=lua_id(own_ship())})
  end
  return 'dock start '..B.docker.start()
 end
 -- Whether the ship is docked at this station: the container X4 names for it (unread: the flight's word is taken).
 -- K.dock_fly ends 'docked' when the ship is docked anywhere (a flight begun while docked elsewhere ends at once).
 local function docked_at_station(station)
  local here=M.container_of(C,own_ship())
  return here==nil or here==plain(station)
 end
 -- One tick of the docking flight (it needs every tick: keys are held tick by tick).
 local function docking_tick()
  B.dock_i=B.dock_i+1
  local row=B.docker.step(B.dock_i)
  if B.docker.done then
   if B.docker.docked_at and docked_at_station(B.dock_station) then
    B.docked_at=B.dock_station
   end
   B.docker=nil
  end
  return row and 'MT_BOT dock '..row or nil
 end

 -- Docked at the mission's station: sell what the mission wants from the station's trade list, as the docked trade
 -- computer does (AddTradeToShipQueue at once, then the menu's signal).
 local function sell(station,wares)
  local parts={}
  local list=env.GetTradeList(lua_id(station))
  for _,w in ipairs(wares) do
   if not w.inventory and not B.sold[w.ware] then
    for i=1,type(list)=='table' and #list or 0 do
     local offer=list[i]
     if offer.ware==w.ware and offer.isbuyoffer and not offer.ismissionoffer then
      B.sold[w.ware]=true
      local ship=lua_id(own_ship())
      env.AddTradeToShipQueue(offer.id,own_ship(),w.amount+M.BOT_GIVE_SPARE,true)
      env.SignalObject(C.GetPlayerID(),'docked_player_trade_added',ship)
      parts[#parts+1]='sell '..w.ware..' offer='..tostring(offer.id)
      break
     end
    end
    if not B.sold[w.ware] then
     parts[#parts+1]='sell '..w.ware..' no_offer'
     B.sold[w.ware]=true
    end
   end
  end
  return #parts>0 and table.concat(parts,' ') or nil
 end

 -- The conversation's hand-in choice: the option whose text names a wanted ware, or the stock "Deliver..." list.
 local function choose_handin(wares)
  local deliver=env.ReadText and env.ReadText(30135,120) or nil
  local names={}
  for _,w in ipairs(wares) do
   local ok,name=pcall(env.GetWareData,w.ware,'name')
   if ok and name then
    names[#names+1]=tostring(name)
   end
  end
  for i=1,6 do
   local text,selectable=env.GetDialogOption(i)
   text=tostring(text or '')
   if text~='' and selectable then
    for _,name in ipairs(names) do
     if text:find(name,1,true) then
      env.SelectDialogOption(i)
      return 'talk choice='..i..' ware='..word(name)
     end
    end
    if deliver and text==deliver then
     env.SelectDialogOption(i)
     return 'talk choice='..i..' list'
    end
   end
  end
  return nil
 end
 -- A talk under way: its hand-in choice, or after M.BOT_TRY_READINGS readings without one the talk ends (nil).
 local function talking(wares)
  local chosen=choose_handin(wares)
  if chosen then
   B.talk_npc=nil
   return chosen
  end
  B.talk_wait=B.talk_wait+1
  if B.talk_wait<M.BOT_TRY_READINGS then
   return 'talk wait npc='..B.talk_npc
  end
  env.CancelConversation()
  B.talk_npc=nil
  return nil
 end
 -- Talk to the first of these people not talked to yet (the comm call of the stock menus).
 local function talk_to(people,wares)
  if B.talk_npc then
   local row=talking(wares)
   if row then
    return row
   end
  end
  for _,npc in ipairs(people) do
   local id=plain(env.ConvertIDTo64Bit(npc))
   if not B.talked[id] then
    B.talked[id]=true
    B.talk_npc=id
    B.talk_wait=0
    env.StartConversationFromMenu('default',npc)
    return 'talk start npc='..id
   end
  end
  return 'talk nobody_left'
 end

 -- Closing in on a target to fight, as a person flies: X4's autopilot stops ~1.2 km from a small hostile (live, 23 Nov:
 -- a mine of "Clear the Way!" was fired at from 1169 m for 30 s without a hit), so within M.BOT_FIGHT_RANGE the
 -- autopilot ends and the throttle keys take the ship in (X4's speed setpoint rises with each tap of accelerate and
 -- stays when the key is let go): a tap while the target is farther than M.BOT_CLOSE and not falling behind, the
 -- same taps of decelerate back once it is near or the ship has passed it; the autopilot again (it turns the ship
 -- towards the target) when the ship has passed it by more than M.BOT_PASSED. The aim assist aims meanwhile.
 -- A key of the stock replay set held for M.BOT_TAP ticks (or `ticks`), in the bot's one key slot: a key held before
 -- is let go first, and the bot's step lets this one go when its time is up (stop() too).
 local function tap(id,ticks)
  if B.key then
   tools.gate.pilot_stock_inject('state',B.key,0)
  end
  tools.gate.pilot_stock_inject('state',id,1)
  B.key=id
  B.key_until=(B.tick or 0)+(tonumber(ticks) or M.BOT_TAP)
 end
 -- One decelerate tap that takes back one of close_in's accelerate taps (their count is B.taps); false when none is
 -- left to take back.
 local function brake()
  if (B.taps or 0)<=0 then
   return false
  end
  tap(M.BOT_KEY_DECELERATE)
  B.taps=B.taps-1
  return true
 end
 local function close_in(target_lua,distance)
  local was=B.fight_distance
  B.fight_distance=distance
  B.taps=B.taps or 0
  local receding=was and distance>was+M.BOT_RECEDE
  if receding and distance>M.BOT_PASSED then
   env.StartAutoPilot(target_lua)
   B.follow=nil
   return 'turn_back taps='..B.taps
  end
  if C.IsAutoPilotActive() then
   env.StopAutoPilot()
   B.follow=nil
  end
  if distance>M.BOT_CLOSE and not receding and B.taps<M.BOT_TAPS then
   tap(M.BOT_KEY_ACCELERATE)
   B.taps=B.taps+1
   return 'close_in taps='..B.taps
  end
  if B.taps>0 and (distance<=M.BOT_CLOSE or receding) then
   tap(M.BOT_KEY_DECELERATE)
   B.taps=B.taps-1
   return 'brake taps='..B.taps
  end
  return 'hold taps='..B.taps
 end

 -- The reading's ctx: what the bot read of the mission and the world, its state and its helpers.
 local function context()
  local ctx={state=B,tools=tools,C=C,env=env,M=M,tick=B.tick,readings=B.steps,
   plain=plain,u64=u64,lua_id=lua_id,word=word,any=M.any,own_ship=own_ship,class_of=class_of,is_docked=is_docked,
   cheat=cheat,guns=guns,tap=tap,brake=brake,close_in=close_in,fly_guidance=fly_guidance,deploy=deploy,give=give,
   start_docking=start_docking,sell=sell,talk_to=talk_to}
  -- Near a target, before an answer: the autopilot ends (unless the ship follows) and the guns stop.
  ctx.settle=function()
   if C.IsAutoPilotActive() and not ctx.follow then
    env.StopAutoPilot()
    B.follow=nil
   end
   guns(false)
  end
  -- Whether a talk with this person is under way, whichever rule opened it (M.talking_with, the TALKERS above).
  ctx.talking_with=function(id)
   return M.talking_with(ctx,plain(id))
  end
  return ctx
 end

 -- No new mission: the first taker whose when(ctx) holds answers (TAKERS). Returns whether one answered, and its row
 -- (nil when it says what the row before said).
 local function take()
  if #M.takers==0 then
   return false,nil
  end
  local ctx=context()
  local ship=own_ship()
  ctx.ship=ship
  ctx.has_ship=tonumber(ship)~=0
  ctx.kind='offer'
  local taker=M.choose_taker(ctx)
  if not taker then
   return false,nil
  end
  local action=taker.act(ctx) or 'wait'
  local row='MT_BOT take='..taker.name..' action='..word(action)
  if row==B.last and B.steps%M.BOT_ROW_EVERY~=0 then
   return true,nil
  end
  B.last=row
  return true,row
 end

 -- One reading: the mission, its objective, its target, and the first rule's answer.
 local function reading()
  local m=newest()
  if not m then
   guns(false)
   if B.had then
    local was=B.had
    B.had=nil
    return 'MT_BOT ended mission='..was
   end
   local answered,row=take()
   if answered then
    return row
   end
   return B.steps==1 and 'MT_BOT no_mission' or nil
  end
  local ctx=context()
  local mid=u64(m.id)
  local mission_lua=lua_id(m.id)
  if B.had~=m.id then
   B.had=m.id
   C.SetActiveMission(mid)
  end
  -- GetMissionDetails takes the mission's place in the list, as the stock menus call it (menu_map: GetMissionDetails(i)
  -- for i = 1..GetNumMissions()); with an ID it answers nothing (live, 23 Nov: every type read nil)
  local details={}
  for i=1,tonumber(env.GetNumMissions()) or 0 do
   local row={env.GetMissionDetails(i)}
   if plain(row[1])==plain(m.id) then
    details=row
    break
   end
  end
  local maintype=tostring(details[6])
  local subtype=tostring(details[7])
  local words=M.type_words(maintype,subtype)
  local objective=C.GetMissionIDObjective2(mid)
  local text=objective.objectiveText~=nil and ffi.string(objective.objectiveText) or ''
  local current=tonumber(objective.curProgress) or 0
  local maximum=tonumber(objective.maxProgress) or 0
  local progress=current..'/'..maximum
  local wares=M.wanted_wares(C,env,mid,mission_lua,maximum-current)
  local target=C.GetMissionIDObjectiveTarget(mid,1)
  if tonumber(target)==0 and tonumber(objective.numTargets)>1 then
   target=C.GetMissionIDObjectiveTarget(mid,2)
  end
  local ship=own_ship()
  local class=tonumber(target)~=0 and class_of(target) or 'none'
  -- a new objective (its text or its target): the built-in talk may call everybody again (talk_to keeps each person
  -- to one talk per objective, not per bot: the same person can be the next step's again)
  local objective_key=plain(m.id)..'|'..text..'|'..plain(target)
  if B.talked_for~=objective_key then
   B.talked_for=objective_key
   B.talked={}
  end
  ctx.mission={id=plain(m.id),raw=m.id,name=m.name}
  ctx.mid=mid
  ctx.mission_lua=mission_lua
  ctx.details=details
  ctx.maintype=maintype
  ctx.subtype=subtype
  ctx.words=words
  ctx.text=text
  ctx.current=current
  ctx.maximum=maximum
  ctx.progress=progress
  ctx.num_targets=tonumber(objective.numTargets)
  ctx.wares=wares
  ctx.target=target
  ctx.target_id=plain(target)
  ctx.class=class
  ctx.ship=ship
  ctx.has_ship=tonumber(ship)~=0
  local info='target=none'
  if ctx.has_ship and (class=='none' or M.BOT_PLACE_CLASSES[class]) then
   ctx.kind='place'
   if tonumber(target)~=0 then
    info='target='..plain(target)..'/'..class
   end
  elseif ctx.has_ship then
   ctx.kind='object'
   info=M.read_object(ctx)
  else
   ctx.kind='none'
  end
  ctx.row_extra={}      -- readers may add 'name=value' words to the row (what they read, for the run's reading)
  local failed=M.read_all(ctx)
  -- the gift of the wares the mission wants, after the readers: a reader that keeps it back says so (ctx.give_skip:
  -- a barter's wares are the barter's own), and a reader that switched the per-mission fields (a thread's submission)
  -- has done so before it
  local given=nil
  if ctx.give_skip~=true and #wares>0 and M.any(words,M.BOT_HANDIN_WORDS) then
   given=give(wares)
  end
  ctx.given=given
  if #failed>0 then
   info=info..' reader_error='..table.concat(failed,',')
  end
  if #ctx.row_extra>0 then
   info=info..' '..table.concat(ctx.row_extra,' ')
  end
  local rule=M.choose(ctx)
  local action=rule and rule.act(ctx) or 'wait'
  if given then
   action=action..' '..given
  end
  local row='MT_BOT mission='..plain(m.id)..' type='..word(maintype)..'/'..word(subtype)..' progress='..progress..' '..info..
   ' action='..word(action)..' objective='..word(text)
  local still=info:gsub(' ([%w_]+)=%S+',function(name) if M.BOT_ROW_VOLATILE[name] then return '' end end)
  local key=progress..'|'..still..'|'..action..'|'..text
  if key==B.last and B.steps%M.BOT_ROW_EVERY~=0 then
   return nil
  end
  B.last=key
  return row
 end

 local function step(i)
  B.tick=i
  if B.key and i>=B.key_until then    -- a throttle tap ends: the key is let go (X4 keeps the speed it set)
   tools.gate.pilot_stock_inject('state',B.key,0)
   B.key=nil
  end
  if B.docker then
   local row=docking_tick()
   if row then
    return row
   end
  end
  if i%every~=0 then
   return nil
  end
  B.steps=B.steps+1
  if B.docker then
   return nil
  end
  return reading()
 end
 -- The bot's end: the guns off, a per-tick work under way lets its keys go (its release(): a walk, a suit flight, a
 -- pulse), the key slot let go, and every STOPPER's stop (a held magnet ...).
 local function stop()
  guns(false)
  if B.docker and type(B.docker.release)=='function' then
   pcall(B.docker.release)
  end
  if B.key then
   tools.gate.pilot_stock_inject('state',B.key,0)
   B.key=nil
  end
  for _,stopper in ipairs(M.stoppers) do
   pcall(stopper.stop,B,tools)
  end
 end
 return {step=step,stop=stop}
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The built-in rules (the bot's behaviours before rules existed, in the same order).

-- An objective at a place (a sector, zone or no target): the guidance autopilot; there, the deployables of a deploy,
-- coverage or resource mission.
M.rule{name='place',order=100,
 when=function(ctx)
  return ctx.kind=='place'
 end,
 act=function(ctx)
  ctx.guns(false)
  local deploying=M.any(ctx.words,M.BOT_DEPLOY_WORDS)
  local action=ctx.fly_guidance(ctx.text,deploying)
  if action=='guidance arrived' and deploying then
   action=ctx.deploy(ctx.words,ctx.progress)
  end
  return action
 end}

-- Docked at another station than the target: undock.
M.rule{name='undock',order=200,
 when=function(ctx)
  local state=ctx.state
  return ctx.kind=='object' and state.docked_at~=nil and state.docked_at~=ctx.target_id and ctx.is_docked()
 end,
 act=function(ctx)
  ctx.state.docked_at=nil
  local answer=M.undock(ctx)
  return 'undock '..(answer~=nil and ffi.string(answer) or 'nil')
 end}

-- Far from the target, or a ship to escort: the autopilot to it (it follows).
-- X4's autopilot takes StartAutoPilot to a target it has no path to (one in a sector the player does not know) and
-- drops it at once: live 24 Nov (gm:GM_Scan:1, the trade rule) the autopilot read off and the ship stood for ten
-- minutes while the rule asked again every reading. An ask after which the autopilot is off, the ship in the same sector
-- and no nearer by M.BOT_APPROACH_GAIN is a miss; after M.BOT_APPROACH_MISSES of them the rule flies the mission's
-- guidance instead (Shift+A: the bot's mission is the active one), and the two ways take turns.
M.BOT_APPROACH_MISSES=2
M.BOT_APPROACH_GAIN=1000
M.rule{name='approach',order=300,
 when=function(ctx)
  return ctx.kind=='object' and (not ctx.near or (ctx.follow and ctx.words.escort))
 end,
 act=function(ctx)
  local state=ctx.state
  ctx.guns(false)
  local fly=state.approach
  if fly==nil or fly.target~=ctx.target_id then
   fly={target=ctx.target_id,way='autopilot',misses=0}
   state.approach=fly
  end
  if ctx.C.IsAutoPilotActive() and state.follow==ctx.target_id then
   fly.asked=false
   fly.misses=0
   if ctx.near then
    return 'follow'
   end
   return fly.way=='guidance' and 'approach guidance_flying' or 'autopilot'
  end
  local sector=tostring(ctx.own_sector)
  if fly.asked and sector==fly.sector and not (ctx.distance>=0 and (fly.distance<0 or ctx.distance<fly.distance-M.BOT_APPROACH_GAIN)) then
   fly.misses=fly.misses+1
  else
   fly.misses=0
  end
  if fly.misses>=M.BOT_APPROACH_MISSES then
   fly.way=fly.way=='autopilot' and 'guidance' or 'autopilot'
   fly.misses=0
  end
  if fly.way=='guidance' then
   if ctx.C.IsAutoPilotActive() then   -- Shift+A is a toggle: an autopilot to elsewhere would only be turned off
    fly.asked=false
    state.follow=nil
    ctx.env.StopAutoPilot()
    return 'approach guidance_stop'
   end
   fly.asked,fly.sector,fly.distance=true,sector,ctx.distance
   state.follow=ctx.target_id
   ctx.C.ToggleAutoPilot(false)
   return 'approach guidance'
  end
  fly.asked,fly.sector,fly.distance=true,sector,ctx.distance
  state.follow=ctx.target_id
  ctx.env.StartAutoPilot(ctx.target_lua)
  return ctx.near and 'follow' or 'autopilot'
 end}

-- A ship or station to fight: close in by the throttle keys, then target and guns.
M.rule{name='fight',order=400,
 when=function(ctx)
  return ctx.kind=='object' and ctx.fight and M.BOT_FIGHT_CLASSES[ctx.class]==true
 end,
 act=function(ctx)
  local state=ctx.state
  local moved=ctx.close_in(ctx.target_lua,ctx.distance)
  if state.target~=ctx.target_id then
   state.target=ctx.target_id
   ctx.C.SetSofttarget(ctx.target,'')
  end
  ctx.guns(true)
  return moved..' fire'
 end}

-- A ship or station of an intelligence or scan mission: scan mode and the scan's start.
M.rule{name='scan',order=500,
 when=function(ctx)
  local class=ctx.class
  return ctx.kind=='object' and M.any(ctx.words,M.BOT_SCAN_WORDS) and (class=='ship' or class=='station' or class=='object')
 end,
 act=function(ctx)
  local state=ctx.state
  ctx.settle()
  if state.target~=ctx.target_id then
   state.target=ctx.target_id
   ctx.C.SetSofttarget(ctx.target,'')
  end
  if not state.scan then
   state.scan=true
   ctx.C.StartPlayerActivity('scan')
  end
  local gate=ctx.tools.gate
  return 'scan '..tostring(gate.scan_start and gate.scan_start())
 end}

-- A person: talk, and the hand-in choice.
M.rule{name='npc',order=600,
 when=function(ctx)
  return ctx.kind=='object' and ctx.class=='npc'
 end,
 act=function(ctx)
  ctx.settle()
  return ctx.talk_to({ctx.lua_id(ctx.target)},ctx.wares)
 end}

-- A station of a hand-in or transport mission: dock; docked, sell the wares and hand the items to its people.
M.rule{name='station',order=700,
 when=function(ctx)
  return ctx.kind=='object' and ctx.class=='station' and not ctx.fight and
   (M.any(ctx.words,M.BOT_DOCK_WORDS) or #ctx.wares>0)
 end,
 act=function(ctx)
  local state=ctx.state
  ctx.settle()
  if state.docked_at==ctx.target_id and ctx.is_docked() then
   local sold=ctx.sell(ctx.target_id,ctx.wares)
   if sold then
    return sold
   end
   for _,w in ipairs(ctx.wares) do
    if w.inventory then
     return ctx.talk_to(ctx.env.GetNPCs(ctx.u64(ctx.target)) or {},ctx.wares)
    end
   end
   return 'docked'
  end
  return ctx.start_docking(ctx.target_id)
 end}

-- Anything else in reach: wait for the mission's next step.
M.rule{name='near',order=900,
 when=function(ctx)
  return ctx.kind=='object'
 end,
 act=function(ctx)
  ctx.settle()
  return 'near'
 end}

-- The settings under the names they had in the UI replay core (K.BOT_*), for code that still reads them there; this
-- module is where they live.
if X4LAN_UI_REPLAY_CORE then
 for name,value in pairs(M) do
  if type(name)=='string' and name:match('^BOT_') then
   X4LAN_UI_REPLAY_CORE[name]=value
  end
 end
end
