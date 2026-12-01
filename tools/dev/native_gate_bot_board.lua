-- Boarding (two rules of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog item "boarding" of the 23 Nov
-- mission sweep). The missions: GM_BoardShip 1 and 2 ("Ship Seizure"), the board submissions of the war guilds'
-- Preemptive Offensive threads and of the Scale Plate "Boarding Operation" thread, the board offers of signal leaks (all
-- of them GM_BoardShip with X4's objective.board on an L ship), and md.Boarding's own fight mission, which X4 makes for
-- every boarding operation of the player's (emergent "boarding"). A person captures a ship from a ship of their own
-- like this, and so does the bot:
--   1. fly to the ship (X4's autopilot: it follows a moving ship) and put marines aboard the own ship (the Marines cheat
--      of native_gate_ui_replay.xml, as the plan op marines_stock raises it: the user allows it);
--   2. disable the ship first: its turrets one after another (each the soft target, the aim assist's guns) until at most
--      M.BOARD_TURRETS_LEFT percent of them work, then its shields and hull down to M.BOARD_HULL_GOAL percent (the guns
--      stop there: a destroyed target fails every board mission); the own ship's turrets are switched off first, on
--      their own they would shoot the ship once it turns hostile, and on again when the plan ends (the ship is the
--      player's, the attempts are spent, X4 does not let it be boarded, or the bot reads another mission: rule
--      board_rearm);
--   3. start X4's boarding operation as the map's boarding context does it (menu_map buttonUpdateBoardingOperation):
--      CreateBoardingOperation with the risk levels that step 2 reached (the lowest whose thresholds X4's phase checks
--      already pass), AddAttackerToBoardingOperation with the own ship and every marine aboard, StartBoardingOperation;
--   4. follow the operation's phases (GetCurrentBoardingPhase, as the boarding context reads them) until the ship is the
--      player's: pre_approach the turrets again, approach by the ship with the guns off (X4 launches the pods from the
--      player's ship within 2 km of the target's hull), pre_infiltration the hull to the operation's threshold,
--      infiltration and internalfight the guns off by the ship while the marines cut in and fight.
--
-- NOT CAPTURED: step 3's calls. CreateBoardingOperation, AddAttackerToBoardingOperation and StartBoardingOperation (and
-- Update-, UpdateAttackerOf-, RemoveAttackerFrom- and AbortBoardingOperation) are in the UI guard's conflict group, and
-- no replay family covers or claims them (src/native/engine/lockstep_ui_guard_table.h: covered 0; lockstep_ui_build.h
-- uibuild_claims and lockstep_ui_inventory.h uiinv_calls do not list them; they are no Lua global of K.GLOBALS). With the
-- default guard X4 refuses them on the client that makes them; without it they would change that client's world alone.
-- So the rule makes them only when M.BOARD_STOCK_CAPTURED says the gate captures them (a shared change); until then
-- step 3 answers board_start=uncaptured and the bot holds by the disabled ship with its guns off.
-- STOPGAP, OFF: M.BOARD_MD_START raises the cue BotBoardStart of native_gate_bot_board.xml instead (a UI event of the
-- bot, captured as its cheats are), which makes the same operation with X4's own MD actions on every client in this
-- player's scope. It is no person's call and none of the cheats the rules allow, so it waits for the coordinator.
--
-- Rules (orders):
--   board_rearm      84  the own ship's turrets are off (ctx.state.board_disarmed) and neither board rule below takes
--                        this reading: SetAllTurretsArmed(true) once, then the reading's own rule answers next time.
--                        Before board_operation (85), whose readings it must leave alone, and before every other rule,
--                        which would otherwise fly the session's later missions with the turrets off.
--   board_operation  85  a boarding operation of the player's runs on the objective's ship, or on the ship this bot
--                        boards while the reading is about it (the board mission, or md.Boarding's own mission, whose
--                        steps point at the ship, at the pods or at no object): step 4. Before hunt (90), which would
--                        shoot the boarded ship at that mission's object-less hull step; before the rules at 91-98
--                        (claim 93, fleet 97, hold 98 ...); before fight (400), which would shoot the ship once it
--                        turns hostile.
--   board           210  the objective is to board a ship (X4's objective type 'board', or the mission's type word
--                        'board') that is neither the player's already nor claimable (its crew left it: the claim rule
--                        at 93 takes it): steps 1 to 3, again after an operation that ended without the ship
--                        (M.BOARD_ATTEMPTS at most). After undock (200); before the rules at 240-250 (escort 240,
--                        the subtarget rules 246-248, targeting 250), approach (300) and fight (400), which fly to the
--                        ship and shoot it whole.
--
-- Feedback (as the deploy does it): a way that leaves what is left to destroy where it was for M.BOARD_TRY_READINGS
-- readings (the working turrets and the aimed turret's hull; the ship's shield plus hull) is followed by the next: the
-- next turret, the next flight (M.BOARD_FIRE_WAYS: the autopilot following the ship, the fight's close-in by the
-- throttle keys; M.BOARD_HULL_WAYS for the hull). Before the operation the turrets and the hull are left as they are
-- once every way had its tries (the risk levels then take what is left); during it the ways go round, as the operation
-- waits for them. An autopilot that holds the own ship off farther than M.BOARD_HOLD_FAR (the distance not falling) is
-- followed by the close-in. A marines cheat that does not show is raised again (M.BOARD_MARINE_TRIES), a start whose
-- operation does not show is made again (M.BOARD_START_TRIES).
-- ASSISTED, OFF: M.BOARD_HULL_CHEAT adds the Hull cheat on the mission's target as the last hull way. A cheat on a world
-- object is outside the allowed cheats (the player's own health, credits, items and wares), so it ships off; when the
-- coordinator turns it on to finish a long fight, its row reads way=cheat_assisted and every later row of that ship's
-- plan ends in 'assisted', so that a sweep tells such a capture from a clean one.
--
-- Turret counts: the bot counts the turrets of the ship's upgrade slots (the stock menus' reads); md.Boarding's
-- Phase_Pre_Approach counts every class.turret component of the ship (find_object_component checkoperational=false,
-- boarding.xml), which can be more. So during the operation, when the reading is md.Boarding's destroy-turrets step on
-- the ship, the step's own progress (ctx.current of ctx.maximum) says when the turrets are done, not the bot's count.
--
-- Calls (a person's, captured): StartAutoPilot (autopilot family), the close-in's throttle keys and StopAutoPilot
-- (ctx.close_in), SetSofttarget on the ship and on its turrets (target family), the aim assist's guns (ctx.guns),
-- SetAllTurretsArmed on the own ship (flight family), the Marines cheat (ctx.cheat: AddUITriggeredEvent, events
-- family), the Hull cheat only when M.BOARD_HULL_CHEAT is on. Everything else is a read.
-- Rows: MT_BOT ... action=board_<what>, e.g. board_approach_9000_way=follow_follow_marines_give=30_try=1,
-- board_turrets_3/6_turret=<id>_way=follow_follow_fire, board_hull_72_shield=0_goal=50_way=close_close_in_taps=1_fire,
-- board_start=uncaptured_approach=low/30_insertion=medium/50_follow, board_op_phase=infiltration_hold_follow_distance=1000,
-- board_own_turrets_on_why=captured. Distances in the action are bands of M.BOARD_DISTANCE_BAND metres, so that the
-- row (its key holds the action) is not written anew at every reading.
-- State: ctx.state.board_plans (one plan per target, by its digits), ctx.state.board_target (the ship this bot boards),
-- ctx.state.board_op (board_operation's ship of this reading), ctx.state.board_closing (the ship the close-in's last
-- distance was measured on), ctx.state.board_disarmed (the own ship whose turrets the bot switched off, by its digits).
-- Not taken: guild:x4ep1_trade_subscriptions:*_GUILD_Remove_Obstacles (its Rescue_Ship_2 part claims an ownerless ship
-- and rides there in the suit: the claim and suit rules, no boarding operation).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* name; int32_t skilllevel; uint32_t amount; } RoleTierData;',
  'typedef struct { uint32_t approach; uint32_t insertion; } BoardingRiskThresholds;',
  'bool IsDefensibleBeingBoardedBy(UniverseID defensibleid, const char* factionid);',
  'const char* GetCurrentBoardingPhase(UniverseID defensibletargetid, const char* boarderfactionid);',
  'BoardingRiskThresholds GetBoardingRiskThresholds(UniverseID defensibletargetid, const char* boarderfactionid);',
  'uint32_t GetNumTiersOfRole(const char* role);',
  'uint32_t GetRoleTiers2(RoleTierData* result, uint32_t resultlen, UniverseID controllableid, const char* role, bool includearriving);',
  'size_t GetNumUpgradeSlots(UniverseID destructibleid, const char* macroname, const char* upgradetypename);',
  'UniverseID GetUpgradeSlotCurrentComponent(UniverseID destructibleid, const char* upgradetypename, size_t slot);',
  'bool IsComponentOperational(UniverseID componentid);',
  'void SetAllTurretsArmed(UniverseID defensibleid, bool arm);',
  'bool CreateBoardingOperation(UniverseID defensibletargetid, const char* boarderfactionid, uint32_t approachthreshold, uint32_t insertionthreshold);',
  'bool AddAttackerToBoardingOperation(UniverseID defensibletargetid, UniverseID defensibleboarderid, const char* boarderfactionid, const char* actionid, uint32_t* marinetieramounts, int32_t* marinetierskilllevels, uint32_t nummarinetiers);',
  'bool StartBoardingOperation(UniverseID defensibletargetid, const char* boarderfactionid);'}) do
 pcall(ffi.cdef,line)
end

M.BOARD_HOLD_FAR=1800          -- metres from the ship's centre: farther (or in another sector) the autopilot takes the
                               -- own ship to it; X4 launches the pods within 2 km of the hull (md.Boarding bboxdistanceto)
M.BOARD_MARINES=30             -- marines the cheat puts aboard the own ship (topped up for another operation)
M.BOARD_MARINE_TRIES=2         -- cheats before the bot goes on with the marines it has (none: it reports no_marines)
M.BOARD_TURRETS_LEFT=30        -- percent of the ship's turrets that may still work when the operation starts
M.BOARD_HULL_GOAL=50           -- percent of hull the guns bring the ship down to (the boarding context's 'medium')
M.BOARD_HULL_FLOOR=15          -- percent of hull at or below which the guns never fire at the ship
M.BOARD_TRY_READINGS=5         -- readings without progress before the next way
M.BOARD_TRIES_PER_WAY=3        -- turrets tried with one flight before the next flight
M.BOARD_FIRE_WAYS={'follow','close'}            -- flights while the guns fire: the autopilot, the fight's close-in
M.BOARD_HULL_WAYS={'follow','close'}            -- the hull: the guns with each flight
M.BOARD_HULL_CHEAT=false       -- the Hull cheat on the target as the last hull way: ASSISTED, off (see the header)
M.BOARD_DISTANCE_BAND=500      -- metres: the distance in the action text, rounded down to bands of this size
M.BOARD_START_TRIES=2          -- starts whose operation does not show before the bot stands by
M.BOARD_ATTEMPTS=3             -- operations on one ship (one that ends without the ship is followed by the next)
M.BOARD_FACTION='player'       -- the boarder faction when the own ship's owner cannot be read (the menu names 'player')
M.BOARD_BEHAVIOUR='maintaindistance'   -- the attacker's behaviour (one of X4's boardingbehaviour ids): the own ship is
                                       -- flown by the player, its turrets are off
M.BOARD_POD_MACRO='ship_gen_xs_boardingpod_01_a_macro'   -- md.Boarding's pods (the objective of its "protect" step)
-- The boarding context's risk levels (menu_map initializeBoardingData): the threshold is the percentage of the
-- turrets that may still work when the pods launch (approach) and of the hull at which the marines cut in (insertion).
M.BOARD_RISKS={
 {name='verylow',threshold=20},
 {name='low',threshold=30},
 {name='medium',threshold=50},
 {name='high',threshold=80},
 {name='veryhigh',threshold=100},
}
M.BOARD_STOCK_CAPTURED=false   -- true once the gate captures the boarding context's calls (see the header)
M.BOARD_MD_START=false         -- the stopgap (see the header): off until the coordinator turns it on
M.BOARD_MD_CONTROL='BotBoardStart'     -- its control of the screen X4LAN_UiReplay (native_gate_bot_board.xml)

local FULL_PERCENT=100         -- a hull or threshold that cannot be read counts as full (no fire on it)
local TURRET_HULL_SCALE=1000   -- the aimed turret's hull (0..100) in the feedback key, below one whole turret

-- ---------------------------------------------------------------------------------------------------------------------
-- Reads.

-- A C function of X4's that only reads; nil when it is missing or raises.
local function read_c(ctx,name,...)
 local ok,value=pcall(function(...)
  return ctx.C[name](...)
 end,...)
 if ok then
  return value
 end
 return nil
end

-- A GetComponentData field of a component (a Lua ID); nil when it cannot be read.
local function read_data(ctx,lua_id,field)
 local ok,value=pcall(ctx.env.GetComponentData,lua_id,field)
 if ok then
  return value
 end
 return nil
end

local function nonzero(id)
 return id~=nil and tonumber(id)~=nil and tonumber(id)~=0
end

-- A C string X4 answered (const char*), '' for none (a mocked world answers Lua strings).
local function text_of(value)
 if value==nil then
  return ''
 end
 if type(value)=='string' then
  return value
 end
 return ffi.string(value)
end

-- A percentage GetComponentData answers (hullpercent, shieldpercent), nil for anything else.
local function percent_of(ctx,lua_id,field)
 local value=read_data(ctx,lua_id,field)
 if type(value)=='number' then
  return value
 end
 return nil
end

-- Words joined by blanks, the nil and empty ones left out.
local function join(...)
 local words={}
 for index=1,select('#',...) do
  local value=select(index,...)
  if value~=nil and value~='' then
   words[#words+1]=tostring(value)
  end
 end
 return table.concat(words,' ')
end

-- A distance for the action text: rounded down to M.BOARD_DISTANCE_BAND metres; 'elsewhere' in another sector (-1).
local function distance_band(distance)
 if distance==nil or distance<0 then
  return 'elsewhere'
 end
 local band=M.BOARD_DISTANCE_BAND
 return tostring(math.floor(distance/band)*band)
end

-- The hull's ways: M.BOARD_HULL_WAYS, and the Hull cheat last when M.BOARD_HULL_CHEAT is on.
local function hull_ways()
 local ways={}
 for _,way in ipairs(M.BOARD_HULL_WAYS) do
  ways[#ways+1]=way
 end
 if M.BOARD_HULL_CHEAT then
  ways[#ways+1]='cheat'
 end
 return ways
end

-- A plan's row: 'assisted' at its end once the plan used the Hull cheat (unless the row names it already).
local function mark_assisted(plan,row)
 if plan.assisted and row:find('assisted',1,true)==nil then
  return join(row,'assisted')
 end
 return row
end

-- The ship a rule works on, as the helpers take it: {id=<UniverseID>, lua=<Lua ID>, digits=<text>, distance=<metres
-- from the own ship, -1 in another sector>}.
local function subject_of(ctx,digits)
 local id=ctx.u64(digits)
 local lua=ctx.lua_id(digits)
 local distance=-1
 local own_ok,own_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 local ship_ok,ship_sector=pcall(ctx.env.GetComponentData,lua,'sectorid')
 if own_ok and ship_ok and own_sector~=nil and tostring(own_sector)==tostring(ship_sector) then
  distance=tonumber(ctx.C.GetDistanceBetween(ctx.ship,id)) or -1
 end
 return {id=id,lua=lua,digits=digits,distance=distance}
end

-- The boarder faction: the own ship's owner (the player faction in coop, the slot's own in factions mode).
function M.board_faction(ctx)
 local owner=read_data(ctx,ctx.lua_id(ctx.ship),'owner')
 if type(owner)=='string' and owner~='' then
  return owner
 end
 return M.BOARD_FACTION
end

-- Whether X4 runs a boarding operation of the boarder faction on the ship (the boarding context's own test).
function M.board_running_on(ctx,id)
 return read_c(ctx,'IsDefensibleBeingBoardedBy',id,M.board_faction(ctx))==true
end

-- The operation's phase: setup, pre_approach, approach, pre_infiltration, infiltration, internalfight, failed; '' none.
function M.board_phase(ctx,id)
 return text_of(read_c(ctx,'GetCurrentBoardingPhase',id,M.board_faction(ctx)))
end

-- The operation's two thresholds {approach, insertion} (percent); full each when they cannot be read (no fire then).
function M.board_thresholds(ctx,id)
 local thresholds=read_c(ctx,'GetBoardingRiskThresholds',id,M.board_faction(ctx))
 if thresholds==nil then
  return {approach=FULL_PERCENT,insertion=FULL_PERCENT}
 end
 local approach=tonumber(thresholds.approach) or FULL_PERCENT
 local insertion=tonumber(thresholds.insertion) or FULL_PERCENT
 return {approach=approach,insertion=insertion}
end

-- The objective is to board a ship: X4's objective type, or the mission's type word (GM_BoardShip's missiontype.board).
function M.board_is_objective(ctx)
 if ctx.objective_type=='board' then
  return true
 end
 return ctx.words~=nil and ctx.words.board==true
end

-- The objective's target is one of md.Boarding's pods (its "protect the pods" step).
function M.board_is_pod(ctx)
 return ctx.kind=='object' and read_data(ctx,ctx.target_lua,'macro')==M.BOARD_POD_MACRO
end

-- A ship's turrets as X4's upgrade slots list them (the stock menus' reads; `id` a UniverseID): their number, and the
-- ones that still work as {{id=<UniverseID>, digits, lua}, ...} (a turret X4 cannot answer for counts as working).
function M.board_turrets(ctx,subject)
 return M.board_turrets_of(ctx,subject.id)
end
function M.board_turrets_of(ctx,id)
 local slots=tonumber(read_c(ctx,'GetNumUpgradeSlots',id,'','turret')) or 0
 local total=0
 local working={}
 for slot=1,slots do
  local component=read_c(ctx,'GetUpgradeSlotCurrentComponent',id,'turret',slot)
  if nonzero(component) then
   total=total+1
   if read_c(ctx,'IsComponentOperational',component)~=false then
    local digits=ctx.plain(component)
    working[#working+1]={id=component,digits=digits,lua=ctx.lua_id(digits)}
   end
  end
 end
 return total,working
end

-- The own ship's marines by tier, as the boarding context reads them (GetRoleTiers2): {{skill=<the tier's skill
-- level>, amount=<marines>}, ...} and their total.
function M.board_marines(ctx)
 local tiers={}
 local total=0
 local count=tonumber(read_c(ctx,'GetNumTiersOfRole','marine')) or 0
 if count<=0 then
  return tiers,total
 end
 local data=ffi.new('RoleTierData[?]',count)
 local filled=tonumber(read_c(ctx,'GetRoleTiers2',data,count,ctx.ship,'marine',false)) or 0
 for index=0,math.min(filled,count)-1 do
  local amount=tonumber(data[index].amount) or 0
  tiers[#tiers+1]={skill=tonumber(data[index].skilllevel) or 0,amount=amount}
  total=total+amount
 end
 return tiers,total
end

-- The lowest risk level whose threshold X4's phase check already passes: for the turrets, md.Boarding lets the pods
-- go when the working turrets are at most (turrets x threshold / 100) as a whole number; for the hull, the marines cut
-- in when its percentage is at most the threshold. What cannot be read takes the highest level.
function M.board_risk_for_turrets(total,working)
 if total~=nil and working~=nil then
  for _,risk in ipairs(M.BOARD_RISKS) do
   if working<=math.floor(total*risk.threshold/FULL_PERCENT) then
    return risk
   end
  end
 end
 return M.BOARD_RISKS[#M.BOARD_RISKS]
end
function M.board_risk_for_hull(hull)
 if hull~=nil then
  for _,risk in ipairs(M.BOARD_RISKS) do
   if hull<=risk.threshold then
    return risk
   end
  end
 end
 return M.BOARD_RISKS[#M.BOARD_RISKS]
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The plan of one ship: what the rules did and saw (ctx.state.board_plans, by the ship's digits).

local function new_phase()
 return {done=false,tries=0,stale=0,best=nil,aim=nil,cheated=false}
end

function M.board_plan(ctx,digits)
 local plans=ctx.state.board_plans
 if plans==nil then
  plans={}
  ctx.state.board_plans=plans
 end
 local plan=plans[digits]
 if plan==nil then
  plan={
   target=digits,
   mission=ctx.mission.id,
   approach=new_phase(),
   marine_tries=0,
   marine_wait=0,
   marines=0,
   assisted=false,
   turrets=new_phase(),
   hull=new_phase(),
   start_tries=0,
   start_wait=0,
   op_seen=false,
   attempts=0,
  }
  plans[digits]=plan
 end
 return plan
end

-- One reading of a phase's feedback: a key (what is left to destroy) below its best is progress; M.BOARD_TRY_READINGS
-- readings without progress count one more try.
local function count_try(phase,key)
 if phase.best==nil or key<phase.best then
  phase.best=key
  phase.stale=0
  return
 end
 phase.stale=phase.stale+1
 if phase.stale>=M.BOARD_TRY_READINGS then
  phase.stale=0
  phase.tries=phase.tries+1
 end
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the bot does.

-- X4's autopilot to the ship (it follows a moving one), started once and again whenever it stopped. ctx.state.follow
-- is the approach rule's marker of what the autopilot flies to.
local function follow(ctx,subject)
 local state=ctx.state
 if ctx.C.IsAutoPilotActive() and state.follow==subject.digits then
  return 'follow'
 end
 state.follow=subject.digits
 ctx.env.StartAutoPilot(subject.lua)
 return 'follow_start'
end

-- A flight while the guns fire: 'follow' (the autopilot) or 'close' (the fight's close-in by the throttle keys). The
-- close-in's last distance belongs to the ship it was measured on: a new ship starts without it (else the first
-- reading compares with another target's distance and turns back for nothing).
local function fly(ctx,subject,way)
 if way~='close' then
  return follow(ctx,subject)
 end
 local state=ctx.state
 if state.board_closing~=subject.digits then
  state.board_closing=subject.digits
  state.fight_distance=nil
 end
 return ctx.close_in(subject.lua,subject.distance)
end

-- Farther than M.BOARD_HOLD_FAR: the autopilot (in another sector the only way); in the ship's sector, when the
-- autopilot holds the own ship off there (the distance not falling for M.BOARD_TRY_READINGS readings), the next of
-- M.BOARD_FIRE_WAYS: the close-in by the throttle keys takes it nearer.
local function approach(ctx,plan,subject)
 if subject.distance<0 then
  return follow(ctx,subject)
 end
 local phase=plan.approach
 local way=M.BOARD_FIRE_WAYS[(phase.tries%#M.BOARD_FIRE_WAYS)+1]
 count_try(phase,subject.distance)
 return join('way='..way,fly(ctx,subject,way))
end

-- The soft target on a turret or on the ship (SetSofttarget, the interact menu's "Target": captured), once per change;
-- a new aim starts its feedback afresh.
local function aim(ctx,phase,id,digits)
 if phase.aim==digits then
  return
 end
 phase.aim=digits
 phase.best=nil
 phase.stale=0
 ctx.state.target=digits       -- the fight rule's marker of the soft target: it targets anew when it answers next
 ctx.C.SetSofttarget(id,'')
end

-- Marines aboard the own ship: the Marines cheat (a UI event of the bot, MD Marines: captured, applied on every client
-- in this player's scope) tops them up to M.BOARD_MARINES; when they do not show within M.BOARD_TRY_READINGS readings
-- it is raised again, M.BOARD_MARINE_TRIES times at most. Nil once they are aboard (or the cheats are spent and some
-- are), else the row's words.
local function marines_step(ctx,plan)
 local _,total=M.board_marines(ctx)
 plan.marines=total
 if total>=M.BOARD_MARINES then
  return nil
 end
 if plan.marine_wait>0 then
  plan.marine_wait=plan.marine_wait-1
  return 'marines wait have='..total
 end
 if plan.marine_tries>=M.BOARD_MARINE_TRIES then
  if total>0 then
   return nil
  end
  return 'no_marines tries='..plan.marine_tries
 end
 plan.marine_tries=plan.marine_tries+1
 plan.marine_wait=M.BOARD_TRY_READINGS
 local amount=M.BOARD_MARINES-total
 ctx.cheat('Marines',{ship=ctx.lua_id(ctx.ship),amount=amount})
 return 'marines give='..amount..' try='..plan.marine_tries
end

-- The own ship's turrets off, only when it has any (SetAllTurretsArmed, the flight family: captured), so a ship without
-- turrets is not touched; ctx.state.board_disarmed names the ship until rearm switches them on again.
local function disarm(ctx)
 if ctx.state.board_disarmed~=nil then
  return nil
 end
 local total=M.board_turrets_of(ctx,ctx.ship)
 if total==0 then
  return nil
 end
 ctx.state.board_disarmed=ctx.plain(ctx.ship)
 ctx.C.SetAllTurretsArmed(ctx.ship,false)
 return 'own_turrets_off'
end

-- The turrets disarm switched off, on again (SetAllTurretsArmed, captured) once the plan ends; nil when none are off.
local function rearm(ctx,why)
 local digits=ctx.state.board_disarmed
 if digits==nil then
  return nil
 end
 ctx.state.board_disarmed=nil
 ctx.C.SetAllTurretsArmed(ctx.u64(digits),true)
 return 'own_turrets_on why='..why
end

-- Whether the turrets that may still work are reached: by md.Boarding's own count when `left` (its destroy-turrets
-- step's turrets still to go) is known, else by the bot's count of the upgrade slots' turrets.
local function turrets_reached(total,working,threshold,left)
 if working==0 then
  return true
 end
 if left~=nil then
  return left<=0
 end
 return working<=math.floor(total*threshold/FULL_PERCENT)
end

-- The turrets: one working turret after another is the soft target and the guns fire, until at most `threshold`
-- percent of them work (or md.Boarding's step has `left` none to go). Nil (the phase done) when that is so, when the
-- ship's hull is down to `hull_stop`, or, unless `endless`, when every flight has had its tries.
local function fire_at_turrets(ctx,plan,subject,threshold,hull_stop,endless,left)
 local phase=plan.turrets
 local total,working=M.board_turrets(ctx,subject)
 local hull=percent_of(ctx,subject.lua,'hullpercent')
 local budget=M.BOARD_TRIES_PER_WAY*#M.BOARD_FIRE_WAYS
 local hull_low=hull~=nil and hull<=hull_stop
 local reached=turrets_reached(total,#working,threshold,left)
 if reached or hull_low or (not endless and phase.tries>=budget) then
  phase.done=true
  return nil
 end
 local turret=working[(phase.tries%#working)+1]
 local way_index=math.floor(phase.tries/M.BOARD_TRIES_PER_WAY)%#M.BOARD_FIRE_WAYS+1
 local way=M.BOARD_FIRE_WAYS[way_index]
 aim(ctx,phase,turret.id,turret.digits)
 local turret_hull=percent_of(ctx,turret.lua,'hullpercent') or FULL_PERCENT
 count_try(phase,#working+turret_hull/TURRET_HULL_SCALE)
 local flight=fly(ctx,subject,way)
 ctx.guns(true)
 local x4_left=nil
 if left~=nil then
  x4_left='x4_left='..left
 end
 return join('turrets '..#working..'/'..total,x4_left,'turret='..turret.digits,'way='..way,flight,'fire')
end

-- The Hull cheat on the ship (M.BOARD_HULL_CHEAT only: ASSISTED, see the header), once; the plan's rows say
-- 'assisted' from then on.
local function cheat_hull(ctx,plan,phase,subject,goal,words)
 ctx.guns(false)
 if phase.cheated then
  return join(words,'wait')
 end
 phase.cheated=true
 plan.assisted=true
 ctx.cheat('Hull',{ship=subject.lua,percent=goal})
 return join(words,'percent='..goal)
end

-- The hull: the ship is the soft target and the guns fire until its hull is at `goal` percent (never at or below
-- M.BOARD_HULL_FLOOR); the ways: the guns with each flight (then the Hull cheat once, if M.BOARD_HULL_CHEAT). Nil (the
-- phase done, the guns off) when the hull is down, cannot be read, or, unless `endless`, when every way had its tries.
local function fire_at_hull(ctx,plan,subject,goal,endless)
 local phase=plan.hull
 local ways=hull_ways()
 local hull=percent_of(ctx,subject.lua,'hullpercent')
 local hull_down=hull==nil or hull<=goal or hull<=M.BOARD_HULL_FLOOR
 if hull_down or (not endless and phase.tries>=#ways) then
  phase.done=true
  ctx.guns(false)
  return nil
 end
 local way=ways[(phase.tries%#ways)+1]
 local shield=percent_of(ctx,subject.lua,'shieldpercent') or 0
 aim(ctx,phase,subject.id,subject.digits)
 count_try(phase,hull+shield)
 local way_word='way='..way
 if way=='cheat' then
  way_word='way=cheat_assisted'
 end
 local words=join('hull '..math.floor(hull),'shield='..math.floor(shield),'goal='..goal,way_word)
 if way=='cheat' then
  return cheat_hull(ctx,plan,phase,subject,goal,words)
 end
 local flight=fly(ctx,subject,way)
 ctx.guns(true)
 return join(words,flight,'fire')
end

-- Step 2: the turrets, then the hull; nil once both are done.
local function disable_step(ctx,plan,subject)
 if not plan.turrets.done then
  local row=fire_at_turrets(ctx,plan,subject,M.BOARD_TURRETS_LEFT,M.BOARD_HULL_GOAL,false)
  if row~=nil then
   return row
  end
 end
 if not plan.hull.done then
  return fire_at_hull(ctx,plan,subject,M.BOARD_HULL_GOAL,false)
 end
 return nil
end

-- The boarding context's calls (menu_map buttonUpdateBoardingOperation, addShipToBoardingOperation): the operation with
-- both thresholds, the own ship with every marine of every tier, the start. NOT CAPTURED (see the header): made only
-- when M.BOARD_STOCK_CAPTURED says the gate captures them.
local function stock_start(ctx,subject,approach,insertion)
 local tiers=M.board_marines(ctx)
 local count=math.max(#tiers,1)
 local amounts=ffi.new('uint32_t[?]',count)
 local skills=ffi.new('int32_t[?]',count)
 for index,tier in ipairs(tiers) do
  amounts[index-1]=tier.amount
  skills[index-1]=tier.skill
 end
 local faction=M.board_faction(ctx)
 local C=ctx.C
 local created=C.CreateBoardingOperation(subject.id,faction,approach,insertion)
 local added=C.AddAttackerToBoardingOperation(subject.id,ctx.ship,faction,M.BOARD_BEHAVIOUR,amounts,skills,#tiers)
 local started=C.StartBoardingOperation(subject.id,faction)
 return join('stock','create='..tostring(created),'add='..tostring(added),'start='..tostring(started))
end

-- The stopgap (M.BOARD_MD_START, see the header): the cue BotBoardStart makes the operation with X4's MD actions.
local function md_start(ctx,subject,approach,insertion)
 local values={ship=ctx.lua_id(ctx.ship),target=subject.lua,approach=approach,insertion=insertion}
 ctx.cheat(M.BOARD_MD_CONTROL,values)
 return 'md'
end

-- Step 3: the operation, with the risk levels of what the ship has left; by the ship with the guns off meanwhile.
local function start_step(ctx,plan,subject)
 ctx.guns(false)
 local flight=follow(ctx,subject)
 local total,working=M.board_turrets(ctx,subject)
 local approach=M.board_risk_for_turrets(total,#working)
 local insertion=M.board_risk_for_hull(percent_of(ctx,subject.lua,'hullpercent'))
 local risks=join('approach='..approach.name..'/'..approach.threshold,
  'insertion='..insertion.name..'/'..insertion.threshold)
 if plan.start_wait>0 then
  plan.start_wait=plan.start_wait-1
  return join('start wait',risks,flight)
 end
 if plan.start_tries>=M.BOARD_START_TRIES then
  return join('start failed tries='..plan.start_tries,risks,flight)
 end
 local how=nil
 if M.BOARD_STOCK_CAPTURED then
  how=stock_start(ctx,subject,approach.threshold,insertion.threshold)
 elseif M.BOARD_MD_START then
  how=md_start(ctx,subject,approach.threshold,insertion.threshold)
 else
  return join('start=uncaptured',risks,flight)
 end
 plan.start_tries=plan.start_tries+1
 plan.start_wait=M.BOARD_TRY_READINGS
 return join('start',how,risks,'try='..plan.start_tries)
end

-- An operation ran on the ship and is over while the board objective stands (the ship is not the player's): one
-- attempt more, from the marines on (some died; the ship's turrets and hull may have been repaired).
local function after_operation(plan)
 if not plan.op_seen then
  return nil
 end
 plan.op_seen=false
 plan.attempts=plan.attempts+1
 plan.marine_tries=0
 plan.marine_wait=0
 plan.turrets=new_phase()
 plan.hull=new_phase()
 plan.start_tries=0
 plan.start_wait=0
 return 'op_ended attempt='..plan.attempts
end

-- The ship whose boarding operation this reading belongs to (its digits), nil for none: the objective's own ship while
-- X4 boards it for the player; or the ship this bot boards (ctx.state.board_target) while X4 boards it and the reading
-- is about it: its board mission, or md.Boarding's mission (whose steps point at the ship, at the pods or at no object).
function M.board_operation_target(ctx)
 if type(ctx.state)~='table' or type(ctx.mission)~='table' then
  return nil      -- no reading's ctx: no operation of this bot
 end
 if ctx.kind=='object' and ctx.class=='ship' and M.board_running_on(ctx,ctx.target) then
  return ctx.target_id
 end
 local digits=ctx.state.board_target
 if digits==nil or not M.board_running_on(ctx,ctx.u64(digits)) then
  return nil
 end
 local plans=ctx.state.board_plans or {}
 local plan=plans[digits]
 local own_mission=plan~=nil and plan.mission==ctx.mission.id
 if own_mission or ctx.kind=='place' or ctx.target_id==digits or M.board_is_pod(ctx) then
  return digits
 end
 return nil
end

-- md.Boarding's destroy-turrets step on the ship (the reading is that step: objective type destroy, the ship its object,
-- a maximum): how many turrets X4 still wants destroyed (ctx.maximum less ctx.current), nil for any other reading. X4
-- counts every class.turret component, the bot only the upgrade slots' (see the header).
function M.board_x4_turrets_left(ctx,subject)
 if ctx.kind~='object' or ctx.target_id~=subject.digits or ctx.objective_type~='destroy' then
  return nil
 end
 local maximum=tonumber(ctx.maximum) or 0
 if maximum<=0 then
  return nil
 end
 local current=tonumber(ctx.current) or 0
 return math.max(maximum-current,0)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rules.

-- Step 4: an operation runs; its phase says what the guns do.
M.rule{name='board_operation',order=85,
 when=function(ctx)
  if not ctx.has_ship or type(ctx.state)~='table' then
   return false
  end
  local digits=M.board_operation_target(ctx)
  if digits==nil then
   ctx.state.board_op=nil
   return false
  end
  ctx.state.board_op=subject_of(ctx,digits)
  return true
 end,
 act=function(ctx)
  local subject=ctx.state.board_op
  local plan=M.board_plan(ctx,subject.digits)
  ctx.state.board_target=subject.digits
  if not plan.op_seen then
   plan.op_seen=true
   plan.turrets=new_phase()
   plan.hull=new_phase()
  end
  plan.start_wait=0
  local phase=M.board_phase(ctx,subject.id)
  local thresholds=M.board_thresholds(ctx,subject.id)
  local far=subject.distance<0 or subject.distance>M.BOARD_HOLD_FAR
  local disarmed=disarm(ctx)
  local row=nil
  if far then
   ctx.guns(false)
   row=join('to_ship',approach(ctx,plan,subject))
  elseif phase=='pre_approach' then
   local left=M.board_x4_turrets_left(ctx,subject)
   row=fire_at_turrets(ctx,plan,subject,thresholds.approach,M.BOARD_HULL_FLOOR,true,left)
  elseif phase=='pre_infiltration' then
   row=fire_at_hull(ctx,plan,subject,thresholds.insertion,true)
  end
  if row==nil then
   ctx.guns(false)
   row=join('hold',follow(ctx,subject))
  end
  local phase_word='phase='..(phase~='' and phase or '-')
  local distance_word='distance='..distance_band(subject.distance)
  return mark_assisted(plan,join('board op',phase_word,row,disarmed,distance_word))
 end}

-- The board rule's own test (also board_rearm's): the objective is to board a ship that is neither the player's
-- already (the mission ends by itself) nor claimable (its crew left it: the claim rule at 95 takes it).
function M.board_wants(ctx)
 if not (ctx.has_ship and ctx.kind=='object' and ctx.class=='ship') then
  return false
 end
 if not M.board_is_objective(ctx) then
  return false
 end
 if read_data(ctx,ctx.target_lua,'isplayerowned')==true then
  return false
 end
 return read_data(ctx,ctx.target_lua,'canbeclaimed')~=true
end

-- Steps 1 to 3 with the marines aboard: the own turrets off, the ship disabled, the operation started.
local function board_near(ctx,plan,subject)
 local disarmed=disarm(ctx)
 local row=disable_step(ctx,plan,subject)
 if row==nil then
  row=start_step(ctx,plan,subject)
 end
 return join(row,disarmed)
end

-- Steps 1 to 3 of one reading: the row's words after 'board'.
local function board_reading(ctx,plan,subject)
 if read_data(ctx,subject.lua,'iscapturable')==false then
  ctx.guns(false)                -- X4 does not let it be boarded: no marines, no fire
  return join('not_capturable',follow(ctx,subject),rearm(ctx,'not_capturable'))
 end
 local ended=after_operation(plan)
 if plan.attempts>=M.BOARD_ATTEMPTS then
  ctx.guns(false)
  local gave_up='gave_up attempts='..plan.attempts
  return join(ended,gave_up,follow(ctx,subject),rearm(ctx,'gave_up'))
 end
 if subject.distance<0 or subject.distance>M.BOARD_HOLD_FAR then
  ctx.guns(false)
  local flight=approach(ctx,plan,subject)
  return join(ended,'approach '..distance_band(subject.distance),flight,marines_step(ctx,plan))
 end
 local marines=marines_step(ctx,plan)
 if marines~=nil then
  ctx.guns(false)
  return join(ended,marines,follow(ctx,subject))
 end
 return join(ended,board_near(ctx,plan,subject))
end

-- The own turrets on again: the bot switched them off, and neither board rule takes this reading (the ship is the
-- player's now, or the bot reads another mission). The attempts spent and a ship X4 does not let be boarded are the
-- board rule's own (it switches them on there).
M.rule{name='board_rearm',order=84,
 when=function(ctx)
  if not ctx.has_ship or type(ctx.state)~='table' or ctx.state.board_disarmed==nil then
   return false
  end
  if M.board_operation_target(ctx)~=nil then
   return false
  end
  return not M.board_wants(ctx)
 end,
 act=function(ctx)
  local why='plan_ended'
  local digits=ctx.state.board_target
  if digits~=nil and read_data(ctx,ctx.lua_id(digits),'isplayerowned')==true then
   why='captured'
  end
  return join('board',rearm(ctx,why))
 end}

-- Steps 1 to 3: to the ship, marines aboard, the ship disabled, the operation started.
M.rule{name='board',order=210,
 when=M.board_wants,
 act=function(ctx)
  local subject={id=ctx.target,lua=ctx.target_lua,digits=ctx.target_id,distance=ctx.distance}
  local plan=M.board_plan(ctx,subject.digits)
  ctx.state.board_target=subject.digits
  return mark_assisted(plan,join('board',board_reading(ctx,plan,subject)))
 end}
