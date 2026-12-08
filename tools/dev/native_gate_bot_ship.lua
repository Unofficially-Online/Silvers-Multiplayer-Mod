-- The cargo ship (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 61): a delivery, restock,
-- trade, supply or transport mission whose wares do not fit the player's ship (no storage of their kind, or too little:
-- GM_LargeSupply wants 400..1000 m3 of food, the starter fighter has a few dozen) or whose passengers find no room in it
-- (GM_Transport_Passengers' pickup_person step). The trade rule's wares (ctx.trade_wares) go trip by trip: they are
-- short only when the hold needs more than M.BOT_SHIP_TRADE_TRIPS loads for them (native_gate_bot_ship_find.lua;
-- live 24 Nov a hold of 540 m3 against 558 m3 of GM_LargeSupply's wares made this rule buy a freighter). A person
-- buys a ship that has what is needed and flies it; so does the bot, one step a reading, each step a person's call:
--   find    the nearest shipyard or wharf (own sector, own cluster, then the known clusters) that builds a ship with the
--           right storage (the ship configuration's builder macros: a freighter first, a hold big enough, M before L)
--           and that a person may buy there (the configuration's licence check: the hull ware's trade licence of the
--           yard's owner, no blueprint-only, unresearched or limited hull); the row names what was left out
--           (no_licence=N locked=N)
--   travel  the autopilot to it (StartAutoPilot), within docking range the proven docking flight (ctx.start_docking:
--           K.dock_fly, the DockKit cheat); docked at another station first: undock (UndockPlayerShip). An ask after
--           which the autopilot is off and the ship neither nearer nor in another sector is a miss (live 24 Nov the
--           wharf of another cluster was asked for ten minutes: ap=0, distance=-1, the ship never moved);
--           M.BOT_SHIP_FLY_MISSES of them leave the yard for the next, and after M.BOT_SHIP_FLY_YARDS yards that no
--           flight reached the rule gives up (failed: the other rules play the mission with the ship there is)
--   buy     docked there: credits by the Wallet cheat when the account is short, then the ship configuration's Confirm
--           as the build family's script op 'buy' runs it (native_gate_ui_build_core.lua K.script: the price to the
--           station and AddBuildTask6 with the station's generated loadout, inside the commit scope 'script.buy');
--           the price is the hull's times M.BOT_SHIP_PRICE_FACTOR, named price=est:N in the row (the loadout's own
--           sum, price=N, only with M.BOT_SHIP_PRICE_LOADOUT: see there)
--   build   wait for the build: the player's build task of that macro at the station, the new ship in the fleet; an
--           order that never shows within M.BOT_TRY_READINGS readings is followed by the next macro, then the next yard
--   board   into the new ship: Get Up (the docked menu's GetUp), the transporter to the ship's cockpit
--           (TransportPlayerToTarget: the new ship's own target, else the station's, whose transporter lists the
--           ships docked at it), the pilot's seat (the interact menu's PerformCompSlotPlayerAction on the slot of the
--           cockpit or the ship that X4 names a control position for: GetCompSlotControlPosition, the target monitor's
--           read; its action's "possible" is not asked, it reads the crosshair and the compslot apply answers it);
--           each step again when the player's place has not moved for M.BOT_TRY_READINGS readings, at most
--           M.BOT_SHIP_BOARD_TRIES steps
--   done    seated in the new ship: the bot's docking kit, gifts and sales start again for it (state kit, given, sold),
--           and the other rules play the mission with it
-- A need the bot cannot read (the storage list, the people capacity) is no need: the rule stands aside. A transport
-- mission's item pickup ('pickup'), crew hire ('acquire_crew', ctx.crew_request) and a pickup_person mission with a
-- job on the way (Assisted_Task: a mining ship) are no people need (native_gate_bot_ship_find.lua M.ship_people_step).
-- Order 61: after tutorial_step (60: a tutorial's own steps, also of the missions it makes); before every rule that
-- uses the ship for the mission's wares or people (trade 70, barter 92, passenger,
-- handin, fleet and mining at 95, hunt 90, the built-ins from place 100 on). Those would otherwise take the mission
-- with a ship that cannot carry the load, or, once this rule has a plan, take a reading in the middle of it (an undock
-- from the wharf while the bot waits for the build) and fight it over the ship. The when() holds only on a real
-- storage or passenger gap, or while a plan of this rule runs, so the early order shadows nothing else.
-- Lockstep: every call above is a captured one (presentation/ui/replay/ui_replay.h, presentation/ui/menus/ui_build.h, players/on_foot/pilot_foot.h,
-- presentation/ui/menus/ui_compslot.h); reads decide. Players 2..N: the seat of a ship other than their own is refused by the
-- compslot module (uics_verdicts: ControlPositionAction is slot 1's), so for them the rule only names the need
-- (action 'ship need ... refused slot=K') and stands aside.
-- Per-mission state: ctx.state.ship_plan (the mission's id, the phase and what each phase found).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_SHIP_PRICE_FACTOR=1.5       -- the hull's build price times this: the hull and its generated loadout
M.BOT_SHIP_PRICE_DEFAULT=600000   -- credits paid when X4 names no hull price
-- Add up the generated loadout's ware prices (M.ship_price) in place of the estimate. Off: the loadout is made by a
-- native call (GenerateShipLoadout2) that the build op makes on every client at the apply; whether it draws on the
-- simulation's random numbers is not known, and a read of it on this client only would then make the clients differ.
M.BOT_SHIP_PRICE_LOADOUT=false
M.BOT_SHIP_MONEY_SPARE=100000     -- credits the Wallet cheat adds beyond the price
M.BOT_SHIP_WALLET_READINGS=3      -- readings to wait for the cheat's credits before the try is given up
M.BOT_SHIP_DOCK_TRIES=3           -- docking flights at one yard before the next yard is tried
M.BOT_SHIP_FLY_MISSES=3           -- autopilot asks that left the ship where it was before the next yard is tried
M.BOT_SHIP_FLY_YARDS=3            -- yards no flight reached before the rule gives up
M.BOT_SHIP_FLY_GAIN=1000          -- metres the distance must fall after an ask for the flight to count as begun
M.BOT_SHIP_BUILD_READINGS=450     -- readings the build may take (60 ticks each: 15 minutes)
M.BOT_SHIP_BOARD_TRIES=12         -- boarding steps before the rule gives up
M.BOT_SHIP_NAME='Mission bot freighter'

-- The mission's plan, a new one for a new mission.
function M.ship_plan(ctx)
 local state=ctx.state
 local mission=ctx.mission and ctx.mission.id or '?'
 if not state.ship_plan or state.ship_plan.mission~=mission then
  state.ship_plan={mission=mission,phase='idle'}
 end
 return state.ship_plan
end

local PHASES={}

-- The words of the chosen yard and macro for the rows, with the yard's macros a person may not buy there.
local function choice_words(plan)
 local info=plan.macros[plan.macro_index]
 local words='yard='..plan.yard.digits..'/'..plan.yard.scope..' macro='..info.macro
 local skipped=M.ship_skip_words(plan.skipped)
 if skipped~='' then
  words=words..' '..skipped
 end
 return words
end

-- The first yard from `first` on that builds a fitting ship a person may buy: the plan takes it; false when none is
-- left. plan.skipped: the chosen yard's fitting macros left out; plan.skipped_all: those of every yard looked at.
local function take_yard(ctx,plan,first)
 plan.skipped_all=plan.skipped_all or {}
 for index=first,#plan.yards do
  local yard=plan.yards[index]
  local macros,skipped=M.ship_macros(ctx,yard.id,plan.need,yard.owner)
  for reason,count in pairs(skipped) do
   plan.skipped_all[reason]=(plan.skipped_all[reason] or 0)+count
  end
  if #macros>0 then
   plan.yard_index=index
   plan.yard=yard
   plan.macros=macros
   plan.skipped=skipped
   plan.macro_index=1
   plan.dock_tries=0
   return true
  end
 end
 return false
end

-- The no_yard row's words: how many yards, and every fitting macro left out on the way.
local function no_yard_words(plan)
 local words='yards='..#plan.yards
 local skipped=M.ship_skip_words(plan.skipped_all)
 if skipped~='' then
  words=words..' '..skipped
 end
 return words
end

-- The next way to a ship: the next macro at this yard, else the next yard (back to travel); false when none is left.
local function next_way(ctx,plan)
 plan.wallet=nil
 plan.wait=0
 plan.seen_task=nil
 if plan.macro_index<#plan.macros then
  plan.macro_index=plan.macro_index+1
  plan.phase='buy'
  return true
 end
 if take_yard(ctx,plan,plan.yard_index+1) then
  plan.phase='travel'
  return true
 end
 plan.phase='failed'
 return false
end

function PHASES.find(ctx,plan)
 local need=plan.need
 local slot=tonumber(ctx.tools.own_slot) or 1
 if slot>=2 then
  plan.phase='failed'
  return 'ship need '..need.words..' refused slot='..slot..' another_ships_seat_not_captured'
 end
 if not ctx.tools.build then
  plan.phase='failed'
  return 'ship need '..need.words..' no_build_family'
 end
 plan.yards=M.ship_yards(ctx)
 if not take_yard(ctx,plan,1) then
  plan.phase='failed'
  return 'ship need '..need.words..' no_yard '..no_yard_words(plan)
 end
 plan.phase='travel'
 local info=plan.macros[1]
 return 'ship need '..need.words..' '..choice_words(plan)..' class='..info.class..' hold='..tostring(info.capacity or '?')
end

-- The ship's distance to the yard in metres, or nil in another sector.
local function yard_distance(ctx,yard)
 local env=ctx.env
 local ok,own_sector=pcall(env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 local ok2,yard_sector=pcall(env.GetComponentData,yard.lua,'sectorid')
 if not (ok and ok2) or M.ship_digits(ctx,own_sector)~=M.ship_digits(ctx,yard_sector) then
  return nil
 end
 return tonumber(ctx.C.GetDistanceBetween(ctx.ship,yard.id))
end

-- Whether the player's ship is docked at the yard: the ship's container as X4 has it; only when that cannot be read,
-- the docking flight's record (which another rule's undock may have left behind).
local function docked_at_yard(ctx,yard)
 local ok,container=pcall(function()
  M.ship_declare()
  return ctx.C.GetContextByClass(ctx.ship,'container',false)
 end)
 if ok and container~=nil then
  return ctx.plain(container)==yard.digits
 end
 return ctx.state.docked_at==yard.digits
end

-- The ship's sector as digits ('0' when it cannot be read).
local function ship_sector(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok then
  return '0'
 end
 return M.ship_digits(ctx,sector)
end

-- Whether the last ask for this yard left the ship where it was (the caller has seen the autopilot off): the same
-- sector, and not nearer by M.BOT_SHIP_FLY_GAIN. distance: metres to the yard, nil in another sector.
local function fly_missed(ctx,plan,yard,distance)
 local from=plan.fly_from
 if from==nil or from.yard~=yard.digits then
  return false
 end
 if ship_sector(ctx)~=from.sector then
  return false
 end
 if distance and (from.distance==nil or distance<from.distance-M.BOT_SHIP_FLY_GAIN) then
  return false
 end
 return true
end

-- M.BOT_SHIP_FLY_MISSES asks that never began a flight: the next yard (its words), or, after M.BOT_SHIP_FLY_YARDS
-- yards no flight reached or with no yard left, the rule gives up.
local function yard_unreached(ctx,plan,yard)
 plan.fly_from=nil
 plan.fly_misses=0
 plan.unreached=(plan.unreached or 0)+1
 local words='ship fly_failed yard='..yard.digits..' misses='..M.BOT_SHIP_FLY_MISSES
 if plan.unreached>=M.BOT_SHIP_FLY_YARDS then
  plan.phase='failed'
  return words..' yards_unreached='..plan.unreached
 end
 if not take_yard(ctx,plan,plan.yard_index+1) then
  plan.phase='failed'
  return words..' no_yard_left '..no_yard_words(plan)
 end
 return words..' next '..choice_words(plan)
end

-- Far from the yard: the autopilot to it, asked again whenever it is off; the asks that never began a flight count.
local function fly_to_yard(ctx,plan,yard,distance)
 local shown=math.floor(distance or -1)
 if ctx.C.IsAutoPilotActive() and plan.flying==yard.digits then
  plan.fly_from=nil
  plan.fly_misses=0
  return 'ship flying yard='..yard.digits..' distance='..shown
 end
 if fly_missed(ctx,plan,yard,distance) then
  plan.fly_misses=(plan.fly_misses or 0)+1
 else
  plan.fly_misses=0
 end
 if plan.fly_misses>=M.BOT_SHIP_FLY_MISSES then
  return yard_unreached(ctx,plan,yard)
 end
 plan.flying=yard.digits
 plan.fly_from={yard=yard.digits,distance=distance,sector=ship_sector(ctx)}
 ctx.env.StartAutoPilot(yard.lua)
 local words='ship fly yard='..yard.digits..' distance='..shown
 if plan.fly_misses>0 then
  words=words..' missed='..plan.fly_misses
 end
 return words
end

function PHASES.travel(ctx,plan)
 local state=ctx.state
 local yard=plan.yard
 local docked=ctx.is_docked()
 if docked and docked_at_yard(ctx,yard) then
  state.docked_at=yard.digits
  plan.phase='buy'
  return PHASES.buy(ctx,plan)
 end
 ctx.guns(false)
 if docked then
  -- docked at another station (the mission's or the start's): leave it as the undock rule does
  state.docked_at=nil
  local answer=X4LAN_MISSION_BOT.undock(ctx)
  return 'ship undock '..(answer~=nil and ffi.string(answer) or 'nil')..' for='..yard.digits
 end
 local distance=yard_distance(ctx,yard)
 if distance and distance<M.BOT_DOCK_RANGE then
  plan.fly_from=nil
  plan.fly_misses=0
  plan.dock_tries=plan.dock_tries+1
  if plan.dock_tries>M.BOT_SHIP_DOCK_TRIES then
   if not take_yard(ctx,plan,plan.yard_index+1) then
    plan.phase='failed'
    return 'ship dock_failed yard='..yard.digits..' no_yard_left '..no_yard_words(plan)
   end
   return 'ship dock_failed yard='..yard.digits..' next '..choice_words(plan)
  end
  ctx.settle()
  return 'ship '..ctx.start_docking(yard.digits)..' yard='..yard.digits..' try='..plan.dock_tries
 end
 return fly_to_yard(ctx,plan,yard,distance)
end

-- The ship configuration's Confirm at the yard: the build family's script op 'buy' with this runtime station (its
-- tools read saved IDs; the proxy reads digits). Its answer: the build task's token, '0' refused, or the error.
function M.ship_order(ctx,yard,macro,price)
 local build=ctx.tools.build
 local proxy=setmetatable({},{__index=build.tools})
 proxy.saved_id=function(id)
  return ctx.u64(id)
 end
 local ok,answer=pcall(function()
  local by=build.script({{0,'buy',yard.digits,macro,price,M.BOT_SHIP_NAME}},0,proxy)
  return by[0][1].call(build.session)
 end)
 if not ok then
  return 'error_'..ctx.word(answer)
 end
 -- the token as digits (the native half answers a 64-bit number: '123ULL'; refused: 0)
 local text=tostring(answer)
 return text:match('^(%d+)ULL$') or text:match('^(%d+)$') or ctx.word(text)
end

function PHASES.buy(ctx,plan)
 local info=plan.macros[plan.macro_index]
 local price,estimated=M.ship_price(ctx,plan.yard.id,info)
 -- the row's price: price=N added up from the loadout, price=est:N estimated from the hull
 local price_word='price='..(estimated and 'est:' or '')..price
 local read,money=pcall(ctx.env.GetPlayerMoney)
 money=read and tonumber(money) or nil
 if money and money<price then
  if not plan.wallet then
   plan.wallet=0
   local credits=price-money+M.BOT_SHIP_MONEY_SPARE
   ctx.cheat('Wallet',{credits=credits})
   return 'ship wallet credits='..credits..' '..price_word
  end
  plan.wallet=plan.wallet+1
  if plan.wallet<M.BOT_SHIP_WALLET_READINGS then
   return 'ship wallet wait money='..math.floor(money)..' '..price_word
  end
  plan.phase='failed'
  return 'ship wallet failed money='..math.floor(money)..' '..price_word
 end
 plan.before=M.ship_fleet(ctx)
 plan.price=price
 plan.wait=0
 plan.seen_task=nil
 plan.ship=nil
 plan.phase='build'
 local token=M.ship_order(ctx,plan.yard,info.macro,price)
 plan.token=token
 return 'ship buy '..choice_words(plan)..' '..price_word..' task='..token
end

-- The new ship: a build task's ship that was not in the fleet before the order, else the fleet's new ship of the macro.
local function new_ship(ctx,plan,tasks,macro)
 for _,task in ipairs(tasks) do
  if task.component~='0' and not plan.before[task.component] then
   return task.component
  end
 end
 return M.ship_new_one(ctx,plan.before,macro)
end

function PHASES.build(ctx,plan)
 local info=plan.macros[plan.macro_index]
 local tasks={}
 for _,task in ipairs(M.ship_tasks(ctx,plan.yard.id)) do
  if task.macro==info.macro then
   tasks[#tasks+1]=task
  end
 end
 plan.ship=plan.ship or new_ship(ctx,plan,tasks,info.macro)
 plan.wait=plan.wait+1
 if #tasks>0 then
  plan.seen_task=true
  if plan.wait>M.BOT_SHIP_BUILD_READINGS then
   plan.phase='failed'
   return 'ship build_timeout macro='..info.macro..' tasks='..#tasks
  end
  local stage=tasks[1].building and 'building' or 'queued'
  return 'ship '..stage..' macro='..info.macro..' tasks='..#tasks..' ship='..tostring(plan.ship or '?')
 end
 if plan.ship then
  plan.phase='board'
  plan.board_tries=0
  plan.board_still=0
  plan.board_where=nil
  plan.board_step=nil
  return 'ship built ship='..plan.ship..' macro='..info.macro
 end
 if not plan.seen_task and plan.wait>=M.BOT_TRY_READINGS then
  -- the order shows nowhere: the next macro, or the next yard
  local lost=info.macro
  if not next_way(ctx,plan) then
   return 'ship order_lost macro='..lost..' task='..tostring(plan.token)..' no_way_left'
  end
  return 'ship order_lost macro='..lost..' task='..tostring(plan.token)..' next '..choice_words(plan)
 end
 if plan.wait>M.BOT_SHIP_BUILD_READINGS then
  plan.phase='failed'
  return 'ship build_lost macro='..info.macro
 end
 return 'ship order_wait macro='..info.macro..' task='..tostring(plan.token)
end

-- Seated in the new ship: the bot's per-ship state starts again for it.
local function seated(ctx,plan)
 local state=ctx.state
 plan.phase='done'
 state.kit=false
 state.given={}
 state.sold={}
 state.follow=nil
 state.docked_at=ctx.is_docked() and plan.yard.digits or nil
 return 'ship seated ship='..plan.ship..' tries='..plan.board_tries
end

-- One boarding step from where the player is: Get Up, the transporter, or the seat.
local function board_step(ctx,plan,occupied,container)
 local C=ctx.C
 if occupied~='0' then
  if not ctx.is_docked() then
   plan.phase='travel'
   return 'ship board undocked back_to_yard'
  end
  C.GetUp()
  return 'ship getup from='..occupied
 end
 if container==plan.ship then
  local seat=M.ship_seat(ctx,plan.ship)
  if not seat then
   return 'ship seat none in='..container
  end
  C.PerformCompSlotPlayerAction(seat.slot,seat.id)
  return 'ship seat action='..ctx.word(seat.type)..' position='..ctx.word(seat.position)..' connection='..seat.connection..
   ' possible='..(seat.possible and 'yes' or 'no')
 end
 local on_ship,on_station=M.ship_transport_pick(ctx,plan.ship,plan.yard.digits)
 if on_ship then
  C.TransportPlayerToTarget(M.ship_slot(on_ship))
  return 'ship transport to='..plan.ship..' connection='..on_ship.connection
 end
 if on_station and container~=plan.yard.digits then
  C.TransportPlayerToTarget(M.ship_slot(on_station))
  return 'ship transport to_station='..plan.yard.digits..' connection='..on_station.connection
 end
 return 'ship transport none from='..container
end

function PHASES.board(ctx,plan)
 M.ship_declare()
 local C=ctx.C
 local occupied=ctx.plain(C.GetPlayerOccupiedShipID())
 if occupied==plan.ship then
  return seated(ctx,plan)
 end
 local container=ctx.plain(C.GetPlayerContainerID())
 -- where the player is: the ship it sits in (0 walking) and the container it is in
 local where=occupied..'/'..container
 -- the last step has not moved the player yet: wait for it M.BOT_TRY_READINGS readings, then the step again
 if plan.board_step and where==plan.board_where then
  plan.board_still=plan.board_still+1
  if plan.board_still<M.BOT_TRY_READINGS then
   return 'ship board_wait after='..plan.board_step..' at='..where
  end
 end
 plan.board_tries=plan.board_tries+1
 if plan.board_tries>M.BOT_SHIP_BOARD_TRIES then
  plan.phase='failed'
  return 'ship board_failed at='..where
 end
 local action=board_step(ctx,plan,occupied,container)
 plan.board_step=action:match('^ship (%S+)')
 plan.board_where=where
 plan.board_still=0
 return action..' try='..plan.board_tries
end

M.ship_phases=PHASES

-- Order 61: before every rule that uses the ship (see the header).
M.rule{name='ship',order=61,
 when=function(ctx)
  -- a reading of the bot has its state and its mission (a bare ctx, as a test of the rule order makes, has neither)
  if type(ctx.state)~='table' or type(ctx.mission)~='table' then
   return false
  end
  local plan=M.ship_plan(ctx)
  if plan.phase=='done' or plan.phase=='failed' then
   return false
  end
  if plan.phase=='idle' then
   local need=M.ship_need(ctx)
   if not need then
    return false
   end
   plan.need=need
   plan.phase='find'
  end
  return true
 end,
 act=function(ctx)
  local plan=M.ship_plan(ctx)
  return PHASES[plan.phase](ctx,plan)
 end}
