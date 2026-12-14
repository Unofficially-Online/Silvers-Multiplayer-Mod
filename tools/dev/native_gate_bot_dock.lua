-- Docking and undocking (rules of the mission bot, tools/dev/native_gate_mission_bot.lua): where the ship is docked,
-- read the way the docked menu reads it, decides whether it stays or leaves; a person to talk to is visited by docking
-- at the station (or capital ship) the person is aboard, as a person does it.
--
-- Reader dock (order 20, after the objective reader at 10):
--   ctx.dock_docked     the player's ship is docked (GetComponentData isdocked)
--   ctx.dock_at         docked: the container it is docked at (C.GetContextByClass(ship, 'container'), menu_docked's
--                       reading), as digits; nil when it cannot be read or the ship is not docked
--   ctx.dock_target_in  an object target: the container the target is in or aboard (a person's station, a docked
--                       ship's station), digits, '0' for none, nil when it cannot be read
--   ctx.dock_aboard     docked where the object target is (the target is the dock, or is aboard it); not for a target
--                       to fight. The module's reading counts that as near (its ctx.docked_here and ctx.near, which
--                       this reader set itself before the module did): a person on the station the ship is docked at
--                       is reached the way a person reaches them (on foot or by comm), never by the autopilot, so the
--                       approach rule (300) does not fly a docked ship off towards them and the rules after it
--                       (npc 600, and rules of their own) answer.
--   ctx.state.dock_start_mission / dock_start_at  the mission the first reading saw, and where the ship was docked
--                       then (digits, '?' unread, false when it was not docked): a start or an acceptance that began
--                       docked.
--   Its word in the row (docked only): dockat=<digits or ?>.
--
-- Rules undock_place (order 82) and undock (order 200; it replaces the built-in undock by name, at its order):
-- docked, and the objective is not here. undock_place takes an objective without a target object after the rules of
-- their own at 80-81 that are done docked or leave in their own way (escape, research, craft, the guild's office,
-- build_plot, craft_bench), before the hunt (90) and the guidance flight (place, 100), so that Shift+A is never the
-- way a docked ship is asked to leave (the backlog: starts that begin docked, missions accepted docked such as
-- GM_Patrol variant 3, the tutorials' custom steps); undock takes an object target, where the built-in stood (before
-- approach at 300). Here means: the target is the dock, or is aboard it (a person on the station, a module, a ship
-- docked there; the built-in left when the target turned from the station into its person), or is the player's own
-- ship or aboard it (embark, a passenger who has walked in); an objective that is done docked (wait, embark ...
-- M.BOT_DOCK_STAY_ALWAYS) stays whatever its target, and one without a target object stays when it is done docked
-- (talk, trade, craft, build, and the on-foot pickup, hack and sabotage at a dock ... M.BOT_DOCK_STAY_PLACE). An
-- objective type the bot cannot tell ('' unread, or custom) leaves only the dock where the mission began (a docked
-- start): a dock reached later (a dead drop's container, a person's station) is where such a step is done; a
-- passenger's wait that the passenger reader knows by its text (ctx.passenger_wait, native_gate_bot_passenger.lua)
-- stays wherever it is. The objective type undock always leaves. A talk under way with the target person stays
-- (only while the objective's target is that person: a talk that is over, or another objective, does not hold the ship).
-- When the dock cannot be read the built-in's reading answers (docked at a station the bot flew to that is not the
-- target).
-- The ways, one per M.BOT_UNDOCK_READINGS readings while the ship stays docked: the docked menu's Undock
-- (C.UndockPlayerShip(false), menu_docked's call; its answer, e.g. granted or tradecomputerbusy, is in the row) for a
-- place, every try; for an object target twice, then StartAutoPilot to the target, and round again. What the bot is
-- sure of is the Undock call only: no live row shows whether X4's autopilot (Shift+A or StartAutoPilot) leaves a dock
-- by itself (the 23 Nov rows carry no dock word). StartAutoPilot is the object case's third way only because the
-- approach rule calls it next anyway; the first live run is to show whether the row after 'undock_autopilot' still says
-- dockat=. The reading spacing (5 readings, about 10 s at 60 ticks a reading) is a guess, not X4's undock time.
--
-- Rule dock_stay (order 99: after the hunt at 90, the rules of their own at 93-97 and the hold at 98, which takes the
-- wait and await objectives itself; before the guidance flight at 100): docked, an objective without a target object
-- that waits (M.BOT_DOCK_STAY_ALWAYS) or is done on foot at the dock (M.BOT_DOCK_ON_FOOT: pickup, hack, sabotage). It
-- does nothing but stop the autopilot: the guidance's Shift+A is not pressed while docked (the dead drop's playbook: no
-- guidance autopilot while docked with a pickup objective; the passenger playbooks: stay docked and do nothing until
-- the person has walked aboard; a passenger mission's own waits are rule passenger's, 94). A walk or suit rule takes
-- an order below 99.
--
-- Rule dock (order 250: after undock at 200, which leaves a wrong dock first, and before approach at 300, which would fly
-- the autopilot to a person and stop 1.5 km short of the station, or fly a docked ship away from the person's
-- station: live 23 Nov, GM_Transport_Passengers "Talk to:" docked at the person's station, the built-in undock
-- left when the target turned from the station into the person, then the autopilot stood 1.8 km off): an object
-- target that is not to be fought and is
--   a person aboard a station or an L/XL ship (not the player's own ship, not a small ship, not a suit), or
--   a station or an L/XL ship of a dockat / talkto / pickup_person objective (a station only when the station rule
--   does not dock there: no hand-in words and no wares)
-- Far (another sector, or beyond M.BOT_DOCK_RANGE): the autopilot to that container. Within range: the proven
-- docking flight (ctx.start_docking: K.dock_fly, the DockKit cheat, RequestDockAt). Docked there: the rule stands
-- aside (ctx.dock_aboard: the npc rule, a talk rule or the near rule answers). A flight that ended without the ship
-- docked there is a failed way; after M.BOT_DOCK_FLIGHTS of them the rule stands aside and the built-ins answer (the
-- autopilot to the person and the call within 1.5 km). It stands aside while a talk with the target person is under way.
--
-- Calls (all a person's, captured and replayed in this player's scope): UndockPlayerShip and RequestDockAt (the dock
-- family of presentation/ui/replay/ui_replay.h), StartAutoPilot and StopAutoPilot (the autopilot family), the DockKit cheat
-- (AddUITriggeredEvent, K.GLOBALS). Reads: GetContextByClass, GetComponentData, GetDistanceBetween, IsComponentClass,
-- IsAutoPilotActive. State: ctx.state.dock_*.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

pcall(ffi.cdef,'typedef uint64_t UniverseID;')
pcall(ffi.cdef,'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);')

M.BOT_UNDOCK_READINGS=5     -- readings between two ways of undocking while the ship stays docked
M.BOT_UNDOCK_WAYS=3         -- object target: undock, undock, autopilot
M.BOT_DOCK_FLIGHTS=2        -- docking flights that ended undocked before the rule stands aside
-- Objective types that are done docked, whatever their target; and those done docked when they have no target object.
M.BOT_DOCK_STAY_ALWAYS={wait=true,await=true,embark=true,embark_passenger=true,disembark=true}
-- Done on foot at the dock (gmc_retrieve_dead_drop: pickup with no object, the crate inside the dead drop; the
-- mentor subscription's crates; gm_hackpanel, gm_prisonbreak: hack; gm_sabotage: sabotage). Not usespacesuit (the
-- spacesuit leaves the ship in space: the signal leaks' playbook stops near the station, not docked), board or claim
-- (flown to).
M.BOT_DOCK_ON_FOOT={pickup=true,hack=true,sabotage=true}
M.BOT_DOCK_STAY_PLACE={talkto=true,comm=true,craft=true,research=true,buy=true,sell=true,trade=true,
 acquire_crew=true,acquire_ware=true,acquire_units=true,acquire_blueprint=true,build_project=true,build_station=true,
 build_module=true,build_housing=true,build_ship=true,assign_subordinate=true,confirm_delivery=true,join=true}
for kind in pairs(M.BOT_DOCK_ON_FOOT) do
 M.BOT_DOCK_STAY_PLACE[kind]=true
end
-- Objective types the bot cannot tell apart: they leave only the dock where the mission began.
M.BOT_DOCK_UNKNOWN={['']=true,custom=true}
-- Objective types whose station or capital ship target is docked at.
M.BOT_DOCK_AT_TYPES={dockat=true,talkto=true,pickup_person=true}

-- The container an object is in (digits), '0' for none, nil when it cannot be read.
function M.dock_container(ctx,id)
 local ok,container=pcall(function()
  return ctx.C.GetContextByClass(ctx.u64(id),'container',false)
 end)
 if not ok or container==nil then
  return nil
 end
 return ctx.plain(container)
end

-- Whether a container can be docked at: a station, or an L or XL ship.
function M.dock_dockable(ctx,digits)
 local ok,yes=pcall(function()
  local id=ctx.u64(digits)
  return ctx.C.IsComponentClass(id,'station') or ctx.C.IsComponentClass(id,'ship_l') or
   ctx.C.IsComponentClass(id,'ship_xl')
 end)
 return ok and yes and true or false
end

M.reader{name='dock',order=20,read=function(ctx)
 ctx.dock_docked=false
 ctx.dock_at=nil
 ctx.dock_target_in=nil
 ctx.dock_aboard=false
 if not (ctx.has_ship and M.reading(ctx)) then
  return
 end
 if ctx.kind=='object' then
  ctx.dock_target_in=M.dock_container(ctx,ctx.target)
 end
 ctx.dock_docked=ctx.is_docked()
 local at=nil
 if ctx.dock_docked then
  at=M.dock_container(ctx,ctx.ship)
  if at=='0' then
   at=nil
  end
  ctx.dock_at=at
  ctx.row_extra[#ctx.row_extra+1]='dockat='..(at or '?')
 end
 local state=ctx.state
 local mission=ctx.mission and ctx.mission.id
 if mission and state.dock_start_mission~=mission then
  state.dock_start_mission=mission
  state.dock_start_at=ctx.dock_docked and (at or '?') or false
 end
 if at and ctx.kind=='object' and not ctx.fight and (ctx.target_id==at or ctx.dock_target_in==at) then
  ctx.dock_aboard=true
 end
end}

-- A talk with the objective's target person is under way, whichever rule opened it (the built-in npc rule's call, the
-- talk driver's, a passenger's or a hand-in's own talk: ctx.talking_with of the module).
function M.dock_talking(ctx)
 if ctx.class~='npc' then
  return false
 end
 if type(ctx.talking_with)=='function' then
  return ctx.talking_with(ctx.target_id)
 end
 local npc=type(ctx.state)=='table' and ctx.state.talk_npc or nil
 return npc~=nil and npc==ctx.target_id
end

-- Docked where the mission began (a docked start or a mission accepted docked).
local function began_here(ctx)
 local start=ctx.state.dock_start_at
 if not start then
  return false
 end
 return start=='?' or ctx.dock_at==nil or ctx.dock_at==start
end

-- Whether the objective is where the ship is docked (or is done docked).
function M.dock_here(ctx)
 local kind=ctx.objective_type or ''
 if kind=='undock' then
  return false
 end
 if M.BOT_DOCK_STAY_ALWAYS[kind] or ctx.passenger_wait==true then
  return true
 end
 if ctx.kind=='place' then
  if M.BOT_DOCK_UNKNOWN[kind] then
   return not began_here(ctx)
  end
  return M.BOT_DOCK_STAY_PLACE[kind]==true
 end
 local own=ctx.plain(ctx.ship)
 if ctx.target_id==own or ctx.dock_target_in==own then
  return true
 end
 local dock=ctx.dock_at
 if dock==nil then
  -- unread: the built-in's reading, the station the bot itself docked at
  local docked_at=ctx.state.docked_at
  return docked_at==nil or docked_at==ctx.target_id
 end
 return ctx.target_id==dock or ctx.dock_target_in==dock
end

-- Whether the ship is docked where the objective is not.
local function undock_wanted(ctx)
 if not ctx.has_ship or type(ctx.is_docked)~='function' or M.dock_talking(ctx) then
  return false
 end
 local docked=ctx.dock_docked
 if docked==nil then
  docked=ctx.is_docked()
 end
 return docked and not M.dock_here(ctx)
end

-- Whether rule undock (200) leaves the dock this reading: docked, an object target, and the objective is not here.
-- Rules that leave a dock their own way (foot's errand) stand aside while it does.
function M.dock_leaves(ctx)
 return ctx.kind=='object' and undock_wanted(ctx)
end

-- One way of leaving the dock per M.BOT_UNDOCK_READINGS readings.
local function undock(ctx)
 local state=ctx.state
 local readings=ctx.readings or 0
 -- a new stay at a dock (no undock answered for a while): the ways from the first
 if state.dock_undock_seen==nil or readings-state.dock_undock_seen>M.BOT_UNDOCK_READINGS+1 then
  state.dock_undock_tries=0
  state.dock_undock_at=nil
 end
 state.dock_undock_seen=readings
 ctx.guns(false)
 local dock=ctx.dock_at or '?'
 local tries=state.dock_undock_tries
 if tries>0 and readings-state.dock_undock_at<M.BOT_UNDOCK_READINGS then
  return 'undock wait try='..tries..' dock='..dock
 end
 tries=tries+1
 state.dock_undock_tries=tries
 state.dock_undock_at=readings
 state.docked_at=nil
 local way=((tries-1)%M.BOT_UNDOCK_WAYS)+1
 if ctx.kind=='object' and way==M.BOT_UNDOCK_WAYS then
  ctx.env.StartAutoPilot(ctx.target_lua)
  state.follow=ctx.target_id
  return 'undock autopilot target='..ctx.target_id..' try='..tries..' dock='..dock
 end
 local answer=X4LAN_MISSION_BOT.undock(ctx)
 return 'undock '..(answer~=nil and ffi.string(answer) or 'nil')..' try='..tries..' dock='..dock
end

M.rule{name='undock_place',order=82,
 when=function(ctx)
  return ctx.kind=='place' and undock_wanted(ctx)
 end,
 act=undock}

M.rule{name='undock',order=200,
 when=function(ctx)
  return ctx.kind=='object' and undock_wanted(ctx)
 end,
 act=undock}

M.rule{name='dock_stay',order=99,
 when=function(ctx)
  if ctx.kind~='place' or not ctx.dock_docked then
   return false
  end
  local kind=ctx.objective_type or ''
  return M.BOT_DOCK_STAY_ALWAYS[kind]==true or M.BOT_DOCK_ON_FOOT[kind]==true
 end,
 act=function(ctx)
  ctx.settle()
  return 'dock stay objtype='..ctx.objective_type..' dock='..(ctx.dock_at or '?')
 end}

-- The place to dock at for this objective: its digits and what it is ('person', 'station', 'ship'), or nil.
function M.dock_place(ctx)
 if ctx.kind~='object' or not ctx.has_ship or ctx.fight or type(ctx.plain)~='function' then
  return nil
 end
 local own=ctx.plain(ctx.ship)
 if ctx.class=='npc' then
  local container=ctx.dock_target_in
  if container==nil or container=='0' or container==own or not M.dock_dockable(ctx,container) then
   return nil
  end
  return container,'person'
 end
 if not M.BOT_DOCK_AT_TYPES[ctx.objective_type or ''] or ctx.target_id==own then
  return nil
 end
 if ctx.class=='station' and not ctx.dock_wanted then
  return ctx.target_id,'station'
 end
 if ctx.class=='ship' and M.dock_dockable(ctx,ctx.target_id) then
  return ctx.target_id,'ship'
 end
 return nil
end

-- Whether rule dock answers this reading (the docking flight for a person or a talk-to target): its place, or nil.
-- Not while docked (there: the person is reached aboard and later rules answer; elsewhere and staying, or unread: not
-- this rule's), not while a talk with the person is under way (called from near by: it goes on), and not after
-- M.BOT_DOCK_FLIGHTS failed flights. Rules that dock for the same targets their own way (foot's errand) stand aside
-- while it does.
function M.dock_due(ctx)
 local place=M.dock_place(ctx)
 if not place or ctx.dock_docked then
  return nil
 end
 if M.dock_talking(ctx) then
  return nil
 end
 if ((ctx.state.dock_failed or {})[place] or 0)>=M.BOT_DOCK_FLIGHTS then
  return nil
 end
 return place
end

M.rule{name='dock',order=250,
 when=function(ctx)
  local place=M.dock_place(ctx)
  if not place then
   return false
  end
  local state=ctx.state
  if ctx.dock_docked and ctx.dock_at==place and state.dock_pending==place then
   state.dock_pending=nil      -- the flight docked here: no failure to count
   state.dock_failed=state.dock_failed or {}
   state.dock_failed[place]=0
  end
  return M.dock_due(ctx)~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local place,what=M.dock_place(ctx)
  state.dock_failed=state.dock_failed or {}
  -- the last flight ended and the ship is not docked here: a failed way
  if state.dock_pending==place then
   state.dock_pending=nil
   state.dock_failed[place]=(state.dock_failed[place] or 0)+1
   if state.dock_failed[place]>=M.BOT_DOCK_FLIGHTS then
    return 'dock '..what..'='..place..' gave_up flights='..state.dock_failed[place]
   end
  end
  ctx.guns(false)
  local place_lua=ctx.lua_id(place)
  local ok,place_sector=pcall(ctx.env.GetComponentData,place_lua,'sectorid')
  local ok2,own_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
  local same=ok and ok2 and place_sector~=nil and tostring(place_sector)==tostring(own_sector)
  local distance=same and ctx.C.GetDistanceBetween(ctx.ship,ctx.u64(place)) or -1
  if not same or distance<0 or distance>M.BOT_DOCK_RANGE then
   local flying=ctx.C.IsAutoPilotActive() and state.dock_follow==place
   if not flying then
    state.dock_follow=place
    state.follow=nil
    ctx.env.StartAutoPilot(place_lua)
   end
   return 'dock approach '..what..'='..place..' distance='..math.floor(distance)..(flying and ' flying' or '')
  end
  state.dock_follow=nil
  state.dock_pending=place
  local flight=(state.dock_failed[place] or 0)+1
  return 'dock '..what..'='..place..' flight='..flight..' '..ctx.start_docking(place)
 end}
