-- The in-game tutorials (rules and a reader of the mission bot, tools/dev/native_gate_mission_bot.lua; KEY tutorial): a
-- person plays a tutorial by reading the help box on screen and doing what it asks (page it, open the map, press boost,
-- pick a target); so does the bot, with a step table per tutorial (native_gate_bot_tutorial_tables.lua, registered with
-- X4LAN_MISSION_BOT.tutorial{...}) driven by what it reads: the hint in front of the help queue, the objective's briefing
-- step, type and target, the stock menus on screen. One tutorial per session: any tutorial that starts aborts the others.
--
-- Reader tutorial (order 20, after the objective reader at 10, whose ctx.objective_* it uses):
--   ctx.tutorial          the step table of the tutorial mission this player runs (its name is the table's number and
--                         title, as the tutorial's MD names it: ' 2) ' .. ReadText(30198, 4)), nil when none runs
--   ctx.tutorial_own      the bot's mission is that tutorial (objective fields are the tutorial's); a tutorial makes
--                         missions of its own too (map_missions), whose objectives the other rules play
--   ctx.tutorial_hint     the hint a person sees in front (helptext.lua's queue __CORE_HELPTEXT_QUEUE, read only):
--                         {first=<its first text id>, pages, multi, closable, timed}; nil for none
--   ctx.tutorial_menus    the stock menus on screen, by name (M.BOT_TUTORIAL_MENUS)
--   row words             tut=<name> hint=<first id>/<pages> menus=<names>
-- Rules, in their order:
--   tutorial_hint   41  a hint that waits for a person (pages, or one page without a timeout that may be closed): read
--                       for M.BOT_TUTORIAL_READ readings, then the help text's own key, one press a reading (its arrow
--                       on a paged hint, its close on one page): CallHotkeyScripts, the UI's dispatch of a key to the
--                       addons (helptext.lua's handler then makes its call AddUITriggeredEvent('hintclosed', id, reason),
--                       captured: K.GLOBALS). Before every other rule: the hint gates the tutorial, and a person reads it
--                       first. Feedback: still in front after its pages plus M.BOT_TUTORIAL_EXTRA_PRESSES presses: the
--                       call the hint's close makes (that event), and the box taken off the screen as MD's remove_help
--                       takes it (CallEventScripts 'clearhelptext' 'current'). After the talk driver's call
--                       answer (talk_answer 40): a call asks for 10 to 20 s, a hint waits for the person.
--   tutorial_step   60  the first step of the table that holds (below): its verb. After the hint, before the hunt (90)
--                       and every built-in (place 100 ... near 900), whose guidance toggles, 1.5 km stops and settles do
--                       not play a tutorial's custom objectives.
--   tutorial_hold   91  a table with hold=true, the tutorial's own objective names nothing to fly to (objective.custom
--                       without an object) and no step holds: wait for its hint or timer (rule place would toggle a
--                       guidance autopilot that has no guidance; flying off can abort a tutorial that keeps the player
--                       near where it began). Tables whose steps are other capabilities' leave it off, so that those
--                       rules (any order) keep their objectives; hold_except={<objective type>, ...} leaves those
--                       objectives of a held table to the other rules (modes: the signal leak search, 'find').
--                       Order 91: after the hunt (90), before the rules of their own at 92-97 and the hold (98): a
--                       held tutorial's own objective is the tutorial's, whatever those rules would make of it.
--
-- A STEP: {name=<text>, conditions..., verb=<verb>, <the verb's fields>} or {name, conditions..., seq={<verb spec>, ...}}
-- (the specs one after another, one a reading, each when the last one finished). Conditions (all that are given hold):
--   hint=<id or list>        the hint in front has that first text id
--   step=<n or list>         the objective's briefing step (only while the bot's mission is the tutorial, as below)
--   objtype=<word or list>   the objective's type (GetActiveObjectiveType: 'custom', 'flyto', 'destroy', 'collect', ...)
--   kind=<'place'|'object'>  the bot's reading of the target; class=<class or list>
--   shown=<menu>, hidden=<menu>, activity=<id>, test=function(ctx) ... end
--   sticky=true              once begun, the step stays the bot's until its verb or seq finished (its hint is gone by
--                            then: an open menu takes the hint away; at most M.BOT_TUTORIAL_STICKY readings)
--   ways={<verb spec>, ...}  more ways: the next one when the step held for M.BOT_TUTORIAL_TRIES readings without the
--                            tutorial moving (the hint in front, unless it times out by itself, the objective's step,
--                            text, progress and target)
-- A finished step that the tutorial moved past rests; one it did not move past for M.BOT_TUTORIAL_TRIES readings runs
-- again. A step that no longer holds starts afresh the next time (its episode is over).
-- VERBS (M.tutorial_verbs; each answers its action text, whether it finished and, optionally, skip: its way cannot be
-- taken now, the next one is). World-changing calls only through what the UI replay captures: AddUITriggeredEvent
-- and SignalObject (K.GLOBALS), the bot's known calls (SetSofttarget and RemoveSofttarget: the replay's target family,
-- op target_none; StartAutoPilot, StopAutoPilot, StartPlayerActivity, StopPlayerActivity, the Launch* calls, flight
-- keys of the stock replay set by gate.pilot_stock_inject, guns by gate.pilot_aim_script), the secondary trigger of
-- this client's record (gate.ui_replay_missile_hold), the notification answer (RaisePlayerInteractionEvent, the
-- conversation family). UI-only calls that a person's key or click makes (OpenMenu, Helper.closeMenu, a stock menu's
-- handler, Helper.openInteractMenu, CallHotkeyScripts) change the world only through those captured calls of the
-- stock code they run.
--   open      a stock menu as its top level tab opens it (OpenMenu with the tab's parameter); fresh=true: one that is on
--             screen already when the step asks is closed first (a tutorial listens for the show after it asked); another
--             full screen menu of the list on screen is closed first, as switching a tab does
--   close     a stock menu as Escape closes it (Helper.closeMenu)
--   call      a stock menu's handler, as its button's click runs it (menu[fn](args), args.n for a false or nil among
--             them); the menu must be on screen (open=<its parameter>: opened first when it is not); default_mode=true:
--             only while the menu's mode is nil (its default), else the step's next way at once
--   event     the UI event a click raises, alone (screen, control, value): a stand-in where no handler can make the click
--   interact  the interact menu on an object, as the map's right click opens it (Helper.openInteractMenu): object=
--             'own' (the player's ship), 'target' (the objective's target), 'resupplier' (of the player's fleet)
--   perform   the interact menu's player action of type action=<type>, as its row's click runs it (the menu counts as
--             open when Helper.interactMenuActive and its componentSlot say so: opened from the map it is never shown)
--   speed     accelerate taps (M.BOT_KEY_ACCELERATE) until the ship's speed (GetPlayerSpeed) reaches min m/s
--   stop      the stop key (action 0x7b) until the ship is slower than M.BOT_TUTORIAL_STOPPED m/s
--   boost     the boost key held for M.BOT_TUTORIAL_HOLD ticks
--   activity  the player's activity on (StartPlayerActivity) or off=true (StopPlayerActivity): scan, scan_longrange,
--             travel
--   missile   the secondary trigger held (hold=1) or let go (hold=0), as the long range scan is sent; refused by the
--             gate (0): not finished
--   target    the objective's target as the player's target (SetSofttarget); other=true: the nearest ship or station
--             of the sector that is not the current target; within=<m>: the ship taken that near first (autopilot,
--             stop key, accelerate taps); refresh=true: on a retry of its step a target already set is cleared first
--             (RemoveSofttarget) and set again, so the tutorial hears the change
--   approach  the objective's target as the target, the autopilot to it while it is far, the throttle keys near it
--   fire      as approach, and the guns (the aim assist at the target)
--   fire_at   as fire, at the first objective target of the mission named ReadText(title): a mission the tutorial
--             made beside itself, whichever mission the bot plays
--   collect   the autopilot into the objective's drop and the loot magnet held near it
--   answer    the live question on the target monitor answered, as its key does (gate.md_media_question's ID)
--   accept    the offer whose name is ReadText(title) accepted, as the map's Accept does (its client's 'accept' signal)
--   stock     the deployables cheat (MD Stock) once: macro, M.BOT_TUTORIAL_STOCK of it on the player's ship
--   wait      nothing, the row says why (readings=N: finished after N readings)
--
-- MP (what this file cannot change): a tutorial is one static MD tree, so one runs at a time, and starting any tutorial
-- aborts the one that runs. Its UI events (hintclosed, a menu's show and close, the sidebar's tabs) reach MD without a
-- player: another player's clicks move this player's tutorial too, and its remove_help all wipes every player's hints.
-- player.input.* (mouse steering, controller) is each client's own: the clients' input settings must be the same.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_TUTORIAL_READ=2              -- readings a hint is in front before its first key (map_advanced's 6320: 2 s)
M.BOT_TUTORIAL_EXTRA_PRESSES=2     -- presses beyond a hint's pages before its own event closes it instead
M.BOT_TUTORIAL_TRIES=3             -- readings a step may leave the tutorial where it was before it is tried again
M.BOT_TUTORIAL_STICKY=20           -- readings a begun sticky step keeps the bot at most
M.BOT_TUTORIAL_STOPPED=10          -- m/s: slow enough after the stop key
M.BOT_TUTORIAL_HOLD=30             -- ticks a held flight key (boost) stays down
M.BOT_TUTORIAL_COLLECT_RANGE=2500  -- metres: the loot magnet is held this near a drop
M.BOT_TUTORIAL_STOCK=5             -- deployables of a macro the stock cheat puts on the ship
M.BOT_TUTORIAL_TARGET_RANGE=30000  -- metres: an object farther than this is no 'other' target
M.BOT_TUTORIAL_CREEP=15            -- m/s: accelerate taps take the ship the last metres to a target up to this speed
-- Flight keys of the stock replay set (players/input/pilot_stock.h pstk_replay_states / pstk_replay_actions).
M.BOT_TUTORIAL_KEY_BOOST=0x11      -- state INPUT_STATE_BOOST
M.BOT_TUTORIAL_KEY_MAGNET=0x50     -- state INPUT_STATE_LOOTMAGNET
M.BOT_TUTORIAL_KEY_STOP=0x7b       -- action INPUT_ACTION_STOP (the engine's target speed to 0)
-- The help text's own keys (helptext.lua's onHotkey: the arrow pages and finishes a paged hint, the close closes a
-- hint of one page).
M.BOT_TUTORIAL_HINT_PAGE='INPUT_ACTION_ADDON_HELPTEXT_RIGHT'
M.BOT_TUTORIAL_HINT_CLOSE='INPUT_ACTION_ADDON_HELPTEXT_CLOSE'
-- The stock menus the steps open and the row names; the full screen ones are closed before another one opens.
M.BOT_TUTORIAL_MENUS={'MapMenu','DockedMenu','InteractMenu','PlayerInfoMenu','StationOverviewMenu','OptionsMenu'}
M.BOT_TUTORIAL_FULLSCREEN={MapMenu=true,PlayerInfoMenu=true,StationOverviewMenu=true}
-- Owners whose ships and stations an 'other' target may be (isenemy is not asked: any object will do).
M.BOT_TUTORIAL_OWNERS={'argon','antigone','teladi','ministry','paranid','holyorder','split','freesplit','terran',
 'pioneers','boron','player'}

-- ---------------------------------------------------------------------------------------------------------------------
-- The step tables.

M.tutorials={}

-- Registers a tutorial's step table: {name=<text>, number=<its mission's number>, title={page, line} (its mission's name
-- text), hold=<true: rule tutorial_hold waits on its objectives without a target>, steps={<step>, ...}}; one of the same
-- name before it is replaced. Its verbs are checked as it registers (the tables' file loads after this one).
function M.tutorial(spec)
 assert(type(spec)=='table' and type(spec.name)=='string' and spec.name~='','mission bot tutorial: a table with a name')
 assert(type(spec.number)=='number','mission bot tutorial '..spec.name..': the number of its mission')
 assert(type(spec.title)=='table' and type(spec.title[1])=='number' and type(spec.title[2])=='number',
  'mission bot tutorial '..spec.name..': the title text {page, line}')
 spec.steps=spec.steps or {}
 local names={}
 for index,step in ipairs(spec.steps) do
  assert(type(step.name)=='string','mission bot tutorial '..spec.name..': step '..index..' needs a name')
  assert(not names[step.name],'mission bot tutorial '..spec.name..': two steps named '..step.name)
  names[step.name]=true
  assert(step.verb~=nil or step.seq~=nil or step.ways~=nil,
   'mission bot tutorial '..spec.name..': step '..step.name..' needs a verb, ways or a seq')
  for _,way in ipairs(step.seq or step.ways or {step}) do
   assert(M.tutorial_verbs[way.verb]~=nil,
    'mission bot tutorial '..spec.name..': step '..step.name..' has no verb '..tostring(way.verb))
  end
 end
 M.tutorials[spec.name]=spec
 return spec.name
end

local function trimmed(text)
 local inner=tostring(text or ''):gsub('^%s+','')
 inner=inner:gsub('%s+$','')
 return inner
end

-- The name a tutorial's MD gives its mission: the number as '%2d) ', then the title text (' 2) ' + readtext.{30198}.{4}).
function M.tutorial_mission_name(env,spec)
 if type(env.ReadText)~='function' then
  return nil
 end
 local ok,title=pcall(env.ReadText,spec.title[1],spec.title[2])
 if not ok or type(title)~='string' or title=='' then
  return nil
 end
 return trimmed(string.format('%2d) ',spec.number)..title)
end

-- The registered tutorial a mission's name is, or nil.
function M.tutorial_named(env,name)
 local wanted=trimmed(name)
 for _,spec in pairs(M.tutorials) do
  if M.tutorial_mission_name(env,spec)==wanted then
   return spec
  end
 end
 return nil
end

-- The tutorial this player runs: the bot's mission first, then the other missions in the list (a tutorial's helper
-- mission may be the bot's). Answers the table, the mission's ID digits and whether it is the bot's mission.
local function find_tutorial(ctx)
 local spec=M.tutorial_named(ctx.env,ctx.mission.name)
 if spec then
  return spec,ctx.mission.id,true
 end
 local listed,missions=pcall(ctx.tools.missions.missions_now)
 for _,mission in ipairs(listed and missions or {}) do
  spec=M.tutorial_named(ctx.env,mission.name)
  if spec then
   return spec,ctx.plain(mission.id),false
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the player sees: the stock menus and the help box.

-- A stock menu's table by its name (the probe's tools.menu: the Menus list), nil when there is none.
local function stock_menu(ctx,name)
 local finder=ctx.tools.menu
 if type(finder)~='function' then
  return nil
 end
 local ok,menu=pcall(finder,name)
 if ok and type(menu)=='table' then
  return menu
 end
 return nil
end

-- The interact menu opened from another menu (the map's right click: Helper.openInteractMenu) never sets its shown:
-- only Helper's show callback of a menu of its own does. helper.lua marks such a menu with Helper.interactMenuActive,
-- and the interact menu's showInteractMenu makes its componentSlot (both go again at its close and cleanup).
local function interact_menu_open(ctx,menu)
 if menu.shown then
  return true
 end
 local helper=ctx.env.Helper
 local active=type(helper)=='table' and helper.interactMenuActive==true
 return active and menu.componentSlot~=nil
end

local function menu_shown(ctx,name)
 local menu=stock_menu(ctx,name)
 if menu==nil then
  return false
 end
 if name=='InteractMenu' then
  return interact_menu_open(ctx,menu)
 end
 return menu.shown and true or false
end

local function menus_shown(ctx)
 local shown={}
 for _,name in ipairs(M.BOT_TUTORIAL_MENUS) do
  if menu_shown(ctx,name) then
   shown[name]=true
  end
 end
 return shown
end

-- One entry of helptext.lua's queue as a person sees it: one page (text, textid, duration in seconds, 0 or less for no
-- timeout) or pages (texts, textids, no timeout); allowclose: it has a close. first_value is what the box's close sends
-- as the event's control (the first text id, or 'custom').
local function describe_hint(entry)
 local multi=type(entry.texts)=='table'
 local first
 if multi then
  first=type(entry.textids)=='table' and entry.textids[1] or nil
 elseif tonumber(entry.textid) and tonumber(entry.textid)>0 then
  first=entry.textid
 end
 first=first or 'custom'
 local pages=1
 if multi then
  pages=math.max(1,#entry.texts)
 end
 return {entry=entry,first=tostring(first),first_value=first,multi=multi,pages=pages,closable=entry.allowclose==true,
  timed=not multi and (tonumber(entry.duration) or 0)>0,
  whitelist=type(entry.whitelist)=='table' and entry.whitelist or {}}
end

-- The hint in front: the queue's first entry the bot has not closed by the hint's own event (such an entry stays in the
-- queue when the box could not be taken off the screen: helptext.lua shows the next one only after it). Answers the hint
-- (or nil) and whether the box on screen is such a closed one (then no key may be pressed: it would close that one).
local function front_hint(ctx)
 local queue=ctx.env.__CORE_HELPTEXT_QUEUE
 if type(queue)~='table' then
  return nil,false
 end
 local closed=ctx.state.tutorial_closed
 local stale=type(queue[1])=='table' and closed[queue[1]]==true
 for _,entry in ipairs(queue) do
  if type(entry)=='table' and not closed[entry] then
   return describe_hint(entry),stale
  end
 end
 return nil,stale
end

-- A hint that waits for a person: pages (they never time out) or one page without a timeout that has a close.
function M.tutorial_hint_waits(hint)
 if hint.multi then
  return true
 end
 return hint.closable and not hint.timed
end

-- helptext.lua hides its box while the options menu is on screen, unless the hint names it.
local function hint_hidden(ctx,hint)
 return ctx.tutorial_menus.OptionsMenu==true and not hint.whitelist.OptionsMenu
end

local function own_objective_type(ctx)
 local kind=tostring(ctx.objective_type or '')
 return (kind:gsub('^objective%.',''))
end

-- The tutorial's state in the bot's table: per tutorial mission; hints by their queue entry (weak keys).
local function tutorial_state(ctx,mission_id)
 local state=ctx.state
 if not state.tutorial_closed then
  state.tutorial_closed=setmetatable({},{__mode='k'})
  state.tutorial_hints=setmetatable({},{__mode='k'})
 end
 if state.tutorial_for~=mission_id then
  state.tutorial_for=mission_id
  state.tutorial_steps={}
  state.tutorial_stocked={}
 end
end

M.reader{name='tutorial',order=20,read=function(ctx)
 ctx.tutorial=nil
 ctx.tutorial_own=false
 ctx.tutorial_hint=nil
 ctx.tutorial_stale=false
 ctx.tutorial_menus={}
 if not M.reading(ctx) then
  return
 end
 local spec,mission_id,own=find_tutorial(ctx)
 if not spec then
  return
 end
 tutorial_state(ctx,mission_id)
 ctx.tutorial=spec
 ctx.tutorial_own=own
 ctx.tutorial_objtype=own_objective_type(ctx)
 ctx.tutorial_menus=menus_shown(ctx)
 ctx.tutorial_hint,ctx.tutorial_stale=front_hint(ctx)
 local names={}
 for _,name in ipairs(M.BOT_TUTORIAL_MENUS) do
  if ctx.tutorial_menus[name] then
   names[#names+1]=name
  end
 end
 local hint=ctx.tutorial_hint
 ctx.row_extra[#ctx.row_extra+1]='tut='..spec.name..(own and '' or '/helper')
 ctx.row_extra[#ctx.row_extra+1]='hint='..(hint and hint.first..'/'..hint.pages or '-')
 ctx.row_extra[#ctx.row_extra+1]='menus='..(#names>0 and table.concat(names,',') or '-')
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The hint: paged and closed with its own keys.

local function hint_memory(ctx,hint)
 local memory=ctx.state.tutorial_hints[hint.entry]
 if not memory then
  memory={seen=ctx.readings,presses=0}
  ctx.state.tutorial_hints[hint.entry]=memory
 end
 return memory
end

-- The hint's own close without its key: the event the box's close raises (helptext.lua clearHelp: the first text id and
-- the reason; the tutorials do not look at the reason), then the box taken off the screen as MD's remove_help takes it,
-- so the next hint shows. Without CallEventScripts the entry stays in the queue: it is noted as closed.
local function hint_event(ctx,hint,stale)
 ctx.env.AddUITriggeredEvent('hintclosed',hint.first_value,'finished')
 local queue=ctx.env.__CORE_HELPTEXT_QUEUE
 local cleared=false
 if not stale and type(queue)=='table' and queue[1]==hint.entry and type(ctx.env.CallEventScripts)=='function' then
  cleared=pcall(ctx.env.CallEventScripts,'clearhelptext','current')
 end
 if not cleared then
  ctx.state.tutorial_closed[hint.entry]=true
 end
 return 'tutorial hint event '..hint.first..(cleared and ' cleared' or ' left')
end

-- One reading of a hint in front: read it, then its key (one press a reading), then its own event.
function M.tutorial_page(ctx,hint,stale)
 local memory=hint_memory(ctx,hint)
 local read=ctx.readings-memory.seen
 if read<M.BOT_TUTORIAL_READ then
  return 'tutorial hint read '..hint.first
 end
 local keys=type(ctx.env.CallHotkeyScripts)=='function'
 if keys and not stale and memory.presses<hint.pages+M.BOT_TUTORIAL_EXTRA_PRESSES then
  memory.presses=memory.presses+1
  local key=hint.multi and M.BOT_TUTORIAL_HINT_PAGE or M.BOT_TUTORIAL_HINT_CLOSE
  pcall(ctx.env.CallHotkeyScripts,key)
  return 'tutorial hint key '..hint.first..' '..(hint.multi and 'page' or 'close')..' '..memory.presses..'/'..hint.pages
 end
 return hint_event(ctx,hint,stale)
end

M.rule{name='tutorial_hint',order=41,
 when=function(ctx)
  local hint=ctx.tutorial_hint
  return ctx.tutorial~=nil and hint~=nil and M.tutorial_hint_waits(hint) and not hint_hidden(ctx,hint)
 end,
 act=function(ctx)
  return M.tutorial_page(ctx,ctx.tutorial_hint,ctx.tutorial_stale)
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The verbs.

M.tutorial_verbs={}
local VERBS=M.tutorial_verbs

local function player_speed(ctx)
 if type(ctx.env.GetPlayerSpeed)~='function' then
  return nil,nil
 end
 -- normalized speed, target speed, metres per second, boosting, ... (the HUD's speed bar reads the same)
 local ok,_,_,metres,boosting=pcall(ctx.env.GetPlayerSpeed)
 if not ok then
  return nil,nil
 end
 return tonumber(metres),boosting and true or false
end

local function player_activity(ctx)
 if type(ctx.env.GetPlayerActivity)~='function' then
  return nil
 end
 local ok,activity=pcall(ctx.env.GetPlayerActivity)
 if ok and activity~=nil then
  return tostring(activity)
 end
 return nil
end

local function player_target_digits(ctx)
 if type(ctx.env.GetPlayerTarget)~='function' then
  return nil
 end
 local ok,target=pcall(ctx.env.GetPlayerTarget)
 if not ok or target==nil then
  return nil
 end
 return ctx.plain(ctx.env.ConvertIDTo64Bit(target))
end

-- A stock menu closed as Escape closes it (the script op menu_close: Helper.closeMenu, then the menu's cleanup).
local function close_menu(ctx,name)
 local menu=stock_menu(ctx,name)
 local helper=ctx.env.Helper
 if not menu or type(helper)~='table' or type(helper.closeMenu)~='function' then
  return false
 end
 local ok=pcall(helper.closeMenu,menu,'close')
 if type(menu.cleanup)=='function' then
  pcall(menu.cleanup)
 end
 ctx.tutorial_menus[name]=nil
 return ok
end

-- A stock menu opened as its top level tab opens it. The parameter is a copy: helper.lua keeps a menu's parameter and
-- writes its rows into it at the close. On clients of slots 2..N the probe filters OpenMenu (X4LAN_OPEN_MENU_STOCK is the
-- stock one): it keeps the ship menu shut when the stock UI opens it by itself for player 1's docking; this open is the
-- player's own, as their key's, so it goes to the stock function.
local function open_menu(ctx,name,param)
 local copy={}
 for index,value in ipairs(param or {0,0}) do
  copy[index]=value
 end
 local open=ctx.env.X4LAN_OPEN_MENU_STOCK or ctx.env.OpenMenu
 open(name,copy,nil)
end

-- Another full screen menu on screen is closed before a menu opens (as a top level tab switches); its name, or nil.
local function close_other_fullscreen(ctx,wanted)
 for _,name in ipairs(M.BOT_TUTORIAL_MENUS) do
  if M.BOT_TUTORIAL_FULLSCREEN[name] and name~=wanted and ctx.tutorial_menus[name] then
   close_menu(ctx,name)
   return name
  end
 end
 return nil
end

-- The verbs' memory is their own for one try of their step (a retry starts with an empty one).
VERBS.open=function(ctx,spec,memory)
 local name=spec.menu
 if ctx.tutorial_menus[name] then
  -- fresh: a menu on screen that this try did not open was there before the tutorial asked
  if spec.fresh and not memory.opened then
   close_menu(ctx,name)
   return 'reopen close '..name,false
  end
  return 'open '..name..' shown',true
 end
 if M.BOT_TUTORIAL_FULLSCREEN[name] or name=='DockedMenu' then
  local other=close_other_fullscreen(ctx,name)
  if other then
   return 'open '..name..' close '..other,false
  end
 end
 open_menu(ctx,name,spec.param)
 memory.opened=true
 return 'open '..name,false
end

VERBS.close=function(ctx,spec,memory)
 if not ctx.tutorial_menus[spec.menu] then
  return 'close '..spec.menu..' closed',true
 end
 close_menu(ctx,spec.menu)
 return 'close '..spec.menu,false
end

VERBS.call=function(ctx,spec,memory)
 local menu=stock_menu(ctx,spec.menu)
 if not menu or not ctx.tutorial_menus[spec.menu] then
  if spec.open then
   open_menu(ctx,spec.menu,spec.open)
   return 'call '..spec.menu..' open',false
  end
  return 'call '..spec.menu..' not_shown',false
 end
 if type(menu[spec.fn])~='function' then
  return 'call '..spec.menu..'.'..spec.fn..' no_function',false
 end
 -- default_mode: a handler that does what the menu's current mode does (the map's click reserves a build plot in
 -- 'selectbuildlocation', runs an order's callback in the order parameter modes) runs only in the default mode
 if spec.default_mode and menu.mode~=nil then
  return 'call '..spec.menu..'.'..spec.fn..' mode_'..ctx.word(tostring(menu.mode)),false,true
 end
 local args=spec.args or {}
 local ok,why=pcall(menu[spec.fn],unpack(args,1,args.n or #args))
 local text='call '..spec.menu..'.'..spec.fn..(spec.args and ' '..tostring(args[args.n or #args]) or '')
 if not ok then
  return text..' failed '..ctx.word(tostring(why):sub(1,60)),false
 end
 return text,true
end

VERBS.event=function(ctx,spec,memory)
 ctx.env.AddUITriggeredEvent(spec.screen,spec.control,spec.value)
 return 'event '..spec.screen..'/'..(spec.control~='' and spec.control or '-'),true
end

-- The objects the interact menu and the 'other' target are about.
local function own_ship_64(ctx)
 return ctx.env.ConvertStringTo64Bit(ctx.plain(ctx.ship))
end

-- A ship of the player's resupply fleet: a resupplier with a commander or subordinates (tutorial_resupply's check).
local function fleet_resupplier(ctx)
 local ok,objects=pcall(ctx.env.GetContainedObjectsByOwner,'player')
 for _,object in ipairs(ok and type(objects)=='table' and objects or {}) do
  local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
  local read,shiptype=pcall(ctx.env.GetComponentData,object,'shiptype')
  if read and shiptype=='resupplier' then
   local commanded,commander=pcall(ctx.env.GetCommander,object)
   local led,subordinates=pcall(ctx.env.GetSubordinates,object)
   local in_fleet=(commanded and commander~=nil) or (led and type(subordinates)=='table' and #subordinates>0)
   if in_fleet then
    return ctx.env.ConvertStringTo64Bit(digits),digits
   end
  end
 end
 return nil
end

VERBS.interact=function(ctx,spec,memory)
 local map=stock_menu(ctx,'MapMenu')
 local helper=ctx.env.Helper
 if not map or not ctx.tutorial_menus.MapMenu then
  return 'interact map_not_shown',false
 end
 if type(helper)~='table' or type(helper.openInteractMenu)~='function' then
  return 'interact no_helper',false
 end
 local component
 local digits
 if spec.object=='resupplier' then
  component,digits=fleet_resupplier(ctx)
 elseif spec.object=='target' then
  if ctx.kind=='object' then
   digits=ctx.target_id
   component=ctx.env.ConvertStringTo64Bit(digits)
  end
 else
  digits=ctx.plain(ctx.ship)
  component=own_ship_64(ctx)
 end
 if not component then
  return 'interact no_'..tostring(spec.object),false
 end
 -- the map's right click on an object passes it with the map's selection lists (none selected here)
 local param={component=component,playerships={},otherobjects={},playerdeployables={},componentmissions={}}
 local ok=pcall(helper.openInteractMenu,map,param)
 return 'interact '..tostring(spec.object)..' '..digits..(ok and '' or ' failed'),ok
end

-- The interact menu's player actions of its object, read as menu_interactmenu.lua lists them (read only).
for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { UniverseID component; const char* connection; } UIComponentSlot;',
  'typedef struct { uint32_t id; const char* text; const char* type; bool ispossible; bool istobedisplayed; } UIAction;',
  'uint32_t GetNumCompSlotPlayerActions(UIComponentSlot compslot);',
  'uint32_t GetCompSlotPlayerActions(UIAction* result, uint32_t resultlen, UIComponentSlot compslot);'}) do
 pcall(ffi.cdef,line)
end

-- The ID of the possible player action of this type on the interact menu's object, or nil.
local function slot_action(ctx,menu,kind)
 local slot=menu.componentSlot
 if slot==nil then
  return nil
 end
 local counted,count=pcall(ctx.C.GetNumCompSlotPlayerActions,slot)
 count=counted and tonumber(count) or 0
 if count==0 then
  return nil
 end
 local actions=ffi.new('UIAction[?]',count)
 count=tonumber(ctx.C.GetCompSlotPlayerActions(actions,count,slot)) or 0
 for index=0,count-1 do
  local action=actions[index]
  if action.type~=nil and ffi.string(action.type)==kind and action.ispossible then
   return tonumber(action.id)
  end
 end
 return nil
end

-- perform: the interact menu's player action of that type, as its row's click runs it (buttonPerformPlayerAction:
-- PerformCompSlotPlayerAction, presentation/ui/menus/ui_compslot.h, then the menu's InteractMenu/perform event).
VERBS.perform=function(ctx,spec,memory)
 local menu=stock_menu(ctx,'InteractMenu')
 if not menu or not ctx.tutorial_menus.InteractMenu then
  return 'perform no_menu',false
 end
 if type(menu.buttonPerformPlayerAction)~='function' then
  return 'perform no_function',false
 end
 local id=slot_action(ctx,menu,spec.action)
 if not id then
  return 'perform no_'..spec.action,false
 end
 local ok=pcall(menu.buttonPerformPlayerAction,id,spec.action)
 return 'perform '..spec.action..' '..id..(ok and '' or ' failed'),ok
end

VERBS.speed=function(ctx,spec,memory)
 local speed=player_speed(ctx)
 if not speed then
  return 'speed unknown',false
 end
 if speed>=spec.min then
  return 'speed '..math.floor(speed)..' reached',true
 end
 ctx.tap(M.BOT_KEY_ACCELERATE)
 return 'speed '..math.floor(speed)..' accelerate',false
end

VERBS.stop=function(ctx,spec,memory)
 local speed=player_speed(ctx)
 if speed and speed<=M.BOT_TUTORIAL_STOPPED then
  return 'stop '..math.floor(speed)..' stopped',true
 end
 if memory.stop_at==nil or ctx.readings-memory.stop_at>=M.BOT_TUTORIAL_TRIES then
  memory.stop_at=ctx.readings
  ctx.tools.gate.pilot_stock_inject('action',M.BOT_TUTORIAL_KEY_STOP,0)
  return 'stop key',speed==nil
 end
 return 'stop slowing '..math.floor(speed or 0),false
end

-- The boost key held for M.BOT_TUTORIAL_HOLD ticks: the module's key slot (ctx.tap with its ticks), which the bot
-- lets go at that tick and at its stop.
VERBS.boost=function(ctx,spec,memory)
 ctx.tap(M.BOT_TUTORIAL_KEY_BOOST,M.BOT_TUTORIAL_HOLD)
 return 'boost',true
end

VERBS.activity=function(ctx,spec,memory)
 local current=player_activity(ctx)
 local wanted_on=not spec.off
 if (current==spec.activity)==wanted_on then
  return 'activity '..spec.activity..(wanted_on and ' on' or ' off'),true
 end
 if wanted_on then
  ctx.C.StartPlayerActivity(spec.activity)
 else
  ctx.C.StopPlayerActivity(spec.activity)
 end
 return 'activity '..spec.activity..(wanted_on and ' start' or ' stop'),false
end

-- The trigger is held from one reading to the next one (a seq's entries run one a reading): about 2 s at the sweep's 60
-- ticks a reading and 30 ticks a second. The release's row says how many ticks it was held (the long range scan fails
-- when it is held longer than 3 s). gate.ui_replay_missile_hold answers 0 when it refused (the UI replay's missiles
-- family or the fire record not armed): then the entry has not finished.
VERBS.missile=function(ctx,spec,memory)
 local gate=ctx.tools.gate
 if type(gate.ui_replay_missile_hold)~='function' then
  return 'missile no_trigger',false
 end
 local ok,taken=pcall(gate.ui_replay_missile_hold,spec.hold)
 if not ok or tonumber(taken)~=1 then
  return 'missile refused',false
 end
 local tick=ctx.tick or 0
 if spec.hold==1 then
  ctx.state.tutorial_trigger_at=tick
  return 'missile hold',true
 end
 local held=''
 if ctx.state.tutorial_trigger_at then
  held=' held='..(tick-ctx.state.tutorial_trigger_at)
 end
 ctx.state.tutorial_trigger_at=nil
 return 'missile release'..held,true
end

-- The nearest ship or station of the player's sector that is not the current target nor the player's own ship.
local function other_object(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return nil
 end
 local current=player_target_digits(ctx)
 local own=ctx.plain(ctx.ship)
 local best
 for _,owner in ipairs(M.BOT_TUTORIAL_OWNERS) do
  local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,owner,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
   local id=ctx.u64(digits)
   local fits=ctx.C.IsComponentClass(id,'ship') or ctx.C.IsComponentClass(id,'station')
   if fits and digits~=current and digits~=own then
    local distance=ctx.C.GetDistanceBetween(ctx.ship,id)
    if distance>=0 and distance<=M.BOT_TUTORIAL_TARGET_RANGE and (not best or distance<best.distance) then
     best={id=id,digits=digits,distance=distance}
    end
   end
  end
 end
 return best
end

-- The ship taken within `within` metres of the objective's target before it is targeted: the autopilot while it is far,
-- then the stop key once it is near; between the two, when the autopilot ended outside (X4's autopilot to a small
-- object stops some way off), an accelerate tap while the ship is slower than M.BOT_TUTORIAL_CREEP m/s (the autopilot
-- left the nose on it). Answers the words of what it did, or nil when the ship is near and slow enough.
local function near_target(ctx,memory,within)
 local distance=ctx.same_sector and ctx.distance or -1
 if distance>=0 and distance<within then
  local speed=player_speed(ctx)
  memory.near_at=memory.near_at or ctx.readings
  if speed and speed>M.BOT_TUTORIAL_STOPPED then
   if ctx.C.IsAutoPilotActive() then
    ctx.env.StopAutoPilot()
   end
   ctx.tools.gate.pilot_stock_inject('action',M.BOT_TUTORIAL_KEY_STOP,0)
   return 'near '..math.floor(distance)..' stop_key'
  end
  return nil
 end
 memory.near_at=nil
 local far=distance<0 or distance>M.BOT_FIGHT_RANGE
 if far or memory.flying~=ctx.target_id then
  if not ctx.C.IsAutoPilotActive() or memory.flying~=ctx.target_id then
   memory.flying=ctx.target_id
   ctx.env.StartAutoPilot(ctx.target_lua)
  end
  return 'near '..math.floor(distance)..' autopilot'
 end
 if ctx.C.IsAutoPilotActive() then
  return 'near '..math.floor(distance)..' autopilot'
 end
 local speed=player_speed(ctx)
 if speed and speed<M.BOT_TUTORIAL_CREEP then
  ctx.tap(M.BOT_KEY_ACCELERATE)
  return 'near '..math.floor(distance)..' creep'
 end
 return 'near '..math.floor(distance)..' coast'
end

-- The objective's target set as the player's target again on a retry of its step: cleared first (RemoveSofttarget, the
-- target family of the UI replay as SetSofttarget: replay op target_none), so the tutorial hears a change of target.
local function target_again(ctx,memory,digits)
 if memory.retry>0 and not memory.cleared and type(ctx.env.RemoveSofttarget)=='function' then
  memory.cleared=true
  ctx.env.RemoveSofttarget()
  return 'target '..digits..' cleared'
 end
 return nil
end

VERBS.target=function(ctx,spec,memory)
 local id
 local digits
 if spec.within and ctx.kind=='object' then
  local moved=near_target(ctx,memory,spec.within)
  if moved then
   return 'target '..moved,false
  end
  -- the tutorial looks for the ship near it about once a second: the target is set a reading after it got there
  if memory.near_at==ctx.readings then
   return 'target near '..math.floor(ctx.distance),false
  end
 end
 if spec.other then
  if memory.other then
   id=ctx.u64(memory.other)
   digits=memory.other
  else
   local best=other_object(ctx)
   if not best then
    return 'target no_other',false
   end
   id=best.id
   digits=best.digits
  end
 else
  if ctx.kind~='object' then
   return 'target none',false
  end
  id=ctx.target
  digits=ctx.target_id
 end
 if player_target_digits(ctx)==digits then
  local cleared=spec.refresh and target_again(ctx,memory,digits)
  if cleared then
   return cleared,false
  end
  return 'target '..digits..' set',true
 end
 memory.other=spec.other and digits or nil
 ctx.C.SetSofttarget(id,'')
 return 'target '..digits,false
end

-- What the bot aims at: the objective's target as the bot read it ({id, digits, lua, distance (-1: another sector)}).
local function objective_aim(ctx)
 if ctx.kind~='object' then
  return nil
 end
 local distance=ctx.same_sector and ctx.distance or -1
 return {id=ctx.target,digits=ctx.target_id,lua=ctx.target_lua,distance=distance}
end

-- The first objective target of the mission named ReadText(title) (a mission the tutorial made beside itself), as an
-- aim; nil when there is no such mission or it names no target.
function M.tutorial_mission_aim(ctx,title)
 local ok,name=pcall(ctx.env.ReadText,title[1],title[2])
 local listed,missions=pcall(ctx.tools.missions.missions_now)
 if not ok or type(name)~='string' or not listed then
  return nil
 end
 for _,mission in ipairs(missions) do
  if trimmed(mission.name)==trimmed(name) then
   local target=ctx.C.GetMissionIDObjectiveTarget(ctx.u64(mission.id),1)
   local digits=ctx.plain(target)
   if digits=='0' then
    return nil
   end
   local lua=ctx.lua_id(digits)
   local read,sector=pcall(ctx.env.GetComponentData,lua,'sectorid')
   local read_own,own_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
   local same=read and read_own and tostring(sector)==tostring(own_sector)
   local distance=same and ctx.C.GetDistanceBetween(ctx.ship,target) or -1
   return {id=target,digits=digits,lua=lua,distance=distance}
  end
 end
 return nil
end

-- An aim as the target, the autopilot to it while it is farther than the fight range (or in another sector), then the
-- throttle keys (ctx.close_in) to M.BOT_CLOSE; answers the words of what it did.
local function approach_aim(ctx,memory,aim)
 if memory.targeted~=aim.digits then
  memory.targeted=aim.digits
  ctx.C.SetSofttarget(aim.id,'')
 end
 local far=aim.distance<0 or aim.distance>M.BOT_FIGHT_RANGE
 if far then
  if not ctx.C.IsAutoPilotActive() or memory.flying~=aim.digits then
   memory.flying=aim.digits
   ctx.env.StartAutoPilot(aim.lua)
  end
  return 'approach '..aim.digits..' autopilot'
 end
 memory.flying=nil
 return 'approach '..aim.digits..' '..ctx.close_in(aim.lua,aim.distance)
end

local function fire_at(ctx,memory,aim)
 local moved=approach_aim(ctx,memory,aim)
 local near=aim.distance>=0 and aim.distance<=M.BOT_FIGHT_RANGE
 ctx.guns(near)
 return moved..(near and ' fire' or '')
end

VERBS.approach=function(ctx,spec,memory)
 local aim=objective_aim(ctx)
 if not aim then
  return 'approach no_target',false
 end
 ctx.guns(false)
 return approach_aim(ctx,memory,aim),false
end

VERBS.fire=function(ctx,spec,memory)
 local aim=objective_aim(ctx)
 if not aim then
  return 'fire no_target',false
 end
 return fire_at(ctx,memory,aim),false
end

-- fire_at: as fire, at the first objective target of the mission named ReadText(title).
VERBS.fire_at=function(ctx,spec,memory)
 local aim=M.tutorial_mission_aim(ctx,spec.title)
 if not aim then
  ctx.guns(false)
  return 'fire_at no_target',false
 end
 return 'fire_at '..fire_at(ctx,memory,aim),false
end

VERBS.collect=function(ctx,spec,memory)
 if ctx.kind~='object' then
  return 'collect no_drop',false
 end
 ctx.guns(false)
 -- the autopilot all the way in: a drop is picked up when the ship touches it (the built-in rules stop at 1.5 km)
 if not ctx.C.IsAutoPilotActive() or memory.flying~=ctx.target_id then
  memory.flying=ctx.target_id
  ctx.env.StartAutoPilot(ctx.target_lua)
 end
 local near=ctx.same_sector and ctx.distance>=0 and ctx.distance<=M.BOT_TUTORIAL_COLLECT_RANGE
 if near then
  ctx.tap(M.BOT_TUTORIAL_KEY_MAGNET,M.BOT_TUTORIAL_HOLD)     -- the loot magnet held, as the boost
  return 'collect '..ctx.target_id..' magnet',false
 end
 return 'collect '..ctx.target_id..' autopilot',false
end

-- This client's interaction ID of the live question on the target monitor (presentation/ui/menus/md_media.h), 0 for none.
function M.tutorial_question(ctx)
 local gate=ctx.tools.gate
 if type(gate.md_media_question)~='function' then
  return 0
 end
 local ok,id=pcall(gate.md_media_question)
 return ok and tonumber(id) or 0
end

VERBS.answer=function(ctx,spec,memory)
 local id=M.tutorial_question(ctx)
 if id==0 then
  return 'answer no_question',false
 end
 ctx.env.RaisePlayerInteractionEvent(id)
 return 'answer '..id,true
end

VERBS.accept=function(ctx,spec,memory)
 local ok,name=pcall(ctx.env.ReadText,spec.title[1],spec.title[2])
 if not ok or type(name)~='string' then
  return 'accept no_name',false
 end
 local listed,offers=pcall(ctx.tools.missions.offers)
 for _,offer in ipairs(listed and offers or {}) do
  if trimmed(offer.name)==trimmed(name) and offer.actor then
   ctx.env.SignalObject(offer.actor,'accept',ctx.env.ConvertStringToLuaID(offer.id))
   return 'accept '..offer.id,true
  end
 end
 return 'accept no_offer',false
end

VERBS.stock=function(ctx,spec,memory)
 local stocked=ctx.state.tutorial_stocked
 if not stocked[spec.macro] then
  stocked[spec.macro]=true
  ctx.cheat('Stock',{ship=ctx.lua_id(ctx.own_ship()),macro=spec.macro,amount=M.BOT_TUTORIAL_STOCK})
  return 'stock '..spec.macro..'='..M.BOT_TUTORIAL_STOCK,true
 end
 return 'stock '..spec.macro..' done',true
end

VERBS.wait=function(ctx,spec,memory)
 memory.waited=(memory.waited or 0)+1
 local finished=spec.readings~=nil and memory.waited>=spec.readings
 return 'wait '..tostring(spec.why or memory.waited),finished
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The steps.

local function listed(value,wanted)
 if type(wanted)=='table' then
  for _,each in ipairs(wanted) do
   if tostring(each)==tostring(value) then
    return true
   end
  end
  return false
 end
 return tostring(wanted)==tostring(value)
end

local OBJECTIVE_FIELDS={'step','objtype','kind','class'}

-- Whether a step's conditions hold for this reading.
local function step_holds(ctx,step)
 for _,field in ipairs(OBJECTIVE_FIELDS) do
  if step[field]~=nil and not ctx.tutorial_own then
   return false                         -- the objective read is another mission's
  end
 end
 local hint=ctx.tutorial_hint
 if step.hint~=nil and not (hint and listed(hint.first,step.hint)) then
  return false
 end
 if step.step~=nil and not listed(ctx.objective_step,step.step) then
  return false
 end
 if step.objtype~=nil and not listed(ctx.tutorial_objtype,step.objtype) then
  return false
 end
 if step.kind~=nil and ctx.kind~=step.kind then
  return false
 end
 if step.class~=nil and not listed(ctx.class,step.class) then
  return false
 end
 if step.shown~=nil and not ctx.tutorial_menus[step.shown] then
  return false
 end
 if step.hidden~=nil and ctx.tutorial_menus[step.hidden] then
  return false
 end
 if step.activity~=nil and player_activity(ctx)~=step.activity then
  return false
 end
 if step.test~=nil and not step.test(ctx) then
  return false
 end
 return true
end

-- What moves when the tutorial moves: the hint in front (not one that times out by itself), the objective's step, text,
-- progress and target.
local function progress_key(ctx)
 local hint=ctx.tutorial_hint
 local front='-'
 if hint and not hint.timed then
  front=hint.first
 end
 local parts={front,tostring(ctx.objective_step),tostring(ctx.text),tostring(ctx.progress),tostring(ctx.target_id)}
 return table.concat(parts,'|')
end

-- A step's memory for its episode: its way, its seq's entry, the progress key and since when it is the same, when it
-- finished; scratch: each verb entry's own memory for this try.
local function step_memory(ctx,step)
 local steps=ctx.state.tutorial_steps
 if not steps[step.name] then
  steps[step.name]={way=1,index=1,scratch={},retries=0}
 end
 return steps[step.name]
end

-- A finished step rests while the tutorial moved past it, or for M.BOT_TUTORIAL_TRIES readings while it did not; then
-- it is tried again from its first entry, with empty verb memories (the try did not take).
local function step_rests(ctx,memory,key)
 if not memory.finished_at then
  return false
 end
 if key~=memory.finished_key then
  return true
 end
 if ctx.readings-memory.finished_at<M.BOT_TUTORIAL_TRIES then
  return true
 end
 memory.finished_at=nil
 memory.finished_key=nil
 memory.index=1
 memory.scratch={}
 memory.retries=(memory.retries or 0)+1
 return false
end

local function sticky_under_way(ctx,step)
 local memory=ctx.state.tutorial_steps[step.name]
 return step.sticky and memory~=nil and memory.begun~=nil and not memory.finished_at and
  ctx.readings-memory.begun<M.BOT_TUTORIAL_STICKY
end

-- The step due this reading, or nil; a step that no longer holds ends its episode (its memory goes).
function M.tutorial_due(ctx)
 local spec=ctx.tutorial
 if not spec then
  return nil
 end
 for _,step in ipairs(spec.steps) do
  if sticky_under_way(ctx,step) then
   return step
  end
 end
 local key=progress_key(ctx)
 local due
 for _,step in ipairs(spec.steps) do
  if step_holds(ctx,step) then
   local memory=step_memory(ctx,step)
   if memory.key~=key then
    memory.key=key
    memory.key_at=ctx.readings          -- the tutorial moved: the readings without progress count from here
   end
   if not due and not step_rests(ctx,memory,key) then
    due=step
   end
  else
   ctx.state.tutorial_steps[step.name]=nil
  end
 end
 return due
end

-- The verb spec of a step's current way (its seq's current entry for a seq), and its slot in the verbs' memories.
local function current_spec(step,memory)
 if step.seq then
  return step.seq[memory.index],memory.index
 end
 local ways=step.ways or {step}
 local way=math.min(memory.way,#ways)
 return ways[way],way
end

-- The next way, when the step has more and the tutorial did not move for M.BOT_TUTORIAL_TRIES readings since it moved
-- last (or since the way before began).
local function next_way(ctx,step,memory)
 if not step.ways or memory.way>=#step.ways then
  return
 end
 if ctx.readings-(memory.key_at or ctx.readings)>=M.BOT_TUTORIAL_TRIES then
  memory.way=memory.way+1
  memory.key_at=ctx.readings
 end
end

-- One reading of a step: feedback (the next way), its verb with its own memory (retry: how often the step ran again
-- after it finished without the tutorial moving), its seq's next entry when the entry finished, its rest when it
-- finished; a verb that answers skip (its way cannot be taken now) hands over to the next way at once.
function M.tutorial_run(ctx,step)
 local memory=step_memory(ctx,step)
 memory.begun=memory.begun or ctx.readings
 next_way(ctx,step,memory)
 local spec,slot=current_spec(step,memory)
 local where=''
 if step.seq then
  where=' '..slot..'/'..#step.seq
 elseif step.ways then
  where=' way='..slot
 end
 memory.scratch[slot]=memory.scratch[slot] or {retry=memory.retries or 0}
 local text,finished,skip=VERBS[spec.verb](ctx,spec,memory.scratch[slot])
 if skip and step.ways and memory.way<#step.ways then
  memory.way=memory.way+1
  memory.key_at=ctx.readings
 end
 if finished then
  if step.seq and memory.index<#step.seq then
   memory.index=memory.index+1
  else
   memory.finished_at=ctx.readings
   memory.finished_key=progress_key(ctx)
  end
 end
 return 'tutorial '..ctx.tutorial.name..' '..step.name..where..' '..text
end

M.rule{name='tutorial_step',order=60,
 when=function(ctx)
  ctx.tutorial_step_due=M.tutorial_due(ctx)
  return ctx.tutorial_step_due~=nil
 end,
 act=function(ctx)
  return M.tutorial_run(ctx,ctx.tutorial_step_due)
 end}

-- Whether the table leaves this objective type out of its hold (hold_except: objectives other rules fly, such as the
-- signal leak search of modes).
local function hold_excepted(spec,objtype)
 for _,kind in ipairs(spec.hold_except or {}) do
  if kind==objtype then
   return true
  end
 end
 return false
end

M.rule{name='tutorial_hold',order=91,
 when=function(ctx)
  local spec=ctx.tutorial
  if spec==nil or spec.hold~=true or not ctx.tutorial_own then
   return false
  end
  if hold_excepted(spec,ctx.tutorial_objtype) then
   return false
  end
  return ctx.kind=='place' and ctx.class=='none'
 end,
 act=function(ctx)
  ctx.settle()
  return 'tutorial '..ctx.tutorial.name..' wait'
 end}
