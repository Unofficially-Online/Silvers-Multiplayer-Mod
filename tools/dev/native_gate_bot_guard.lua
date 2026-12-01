-- The guard (a reader and two rules of the mission bot, tools/dev/native_gate_mission_bot.lua): hold fire near an object
-- the mission protects, keep the fight around it on a leash, and damage a ship to a threshold without killing it.
-- Missions (playbooks of 23 Nov): GM_Rescue_Ship (fly to a stuck ship, then destroy the seeking mines around it; a stray
-- shot, a mine blast at it or a mine 5 km or more from it fails the mission), WE_Distress_Call (a fight mission whose
-- objective protects a container ship: the fight rule shot the container itself, which fails it), GM_RetrieveItem
-- (attack a ship of the client's own faction until its shield and hull are low enough to drop the item: killing it
-- fails).
--
-- Reader guard (order 20, after the objective reader at 10, whose ctx.objective_type and objective_steps it needs):
-- which object this mission protects. It is remembered from reading to reading for the mission, so the reader keeps
-- that memory (and only that) in ctx.state.guard_*: the stuck ship of step 1 is still protected in step 2, when the
-- objective's targets are the mines. The object is remembered from:
--   an objective of type 'protect': its target (any class but a mine);
--   an objective of type 'flyto' or '' whose target is a ship, in a mission with a protect word (rescue, protect):
--   GM_Rescue_Ship's "Fly to: <the stuck ship>";
--   an objective of type 'flyto' or '' whose target is a ship that is not hostile, in a mission whose briefing has a
--   protect step (GetMissionObjectiveStep3's action or text names 'protect'; English game text): WE_Distress_Call
--   shows its 'protect' objective only for moments between two danger checks, the fly-to step is always seen.
-- Never the player's own ship, and never a player-owned object: GM_Rescue_Ship_2 has the player claim the ship it flew
-- to and then fly it; from then on it is forgotten (a claimed ship is the player's to fly, not to guard).
-- Its fields: ctx.guard_protected (digits, nil for none), guard_protected_id (UniverseID), guard_protected_lua,
-- guard_present (it exists, in the player's sector), guard_ship_distance (metres from the player's ship, -1 unknown),
-- guard_target_distance (metres from the objective's target, -1 unknown). Its word in the bot's row: guard=<digits>.
--
-- Rule guard (order 245): after undock (200: a docked ship cannot guard anything), board (210), escort and
-- station_fight (240; escort leaves the guard's protected object to this rule), before the subtarget rules (246-248)
-- and targeting (250: its nearest-of-the-group fight has no line check, and GM_Rescue_Ship's seeking mines sit next to
-- the stuck ship), before targeting_hold (260, the stopgap this rule replaces for protect steps), before approach (300),
-- so the leash wins over the approach's chase of a mine that has gone beyond it, and before fight (400), whose guns it
-- replaces near a protected object or on a ship to damage to a threshold. It takes these kinds of reading:
--   watch   the objective's target is the protected object, near, and the objective protects it or flies to it
--           (type 'protect'; 'flyto' or '' in a mission with the protect words or a protect step): never a shot at
--           it; its attacker (X4's last attack on it within M.BOT_GUARD_ATTACK_RECENT seconds, not by a player-owned
--           object), else a hostile target of the protect objective itself (the targeting reader's pick, which under a
--           protect step is a hostile target only), else the nearest hostile ship within the leash of it is fought
--           instead; nobody: guns off, wait by it. Any other objective on the protected object (claim, board, dock at,
--           talk to, scan, repair) is left to the rules after 245.
--   fight   a fight near the protected object: the objective is of type destroy, attack or '' and its target is a
--           mine, a hostile ship or a fight target of the mission's words (the fight rule's classes; never a lockbox,
--           which is subtarget_lockbox's: its locks are shot, never the box). Only then:
--           leash   the player's ship more than M.BOT_GUARD_LEASH from the protected object (seeking mines follow
--                   the player's ship; GM_Rescue_Ship fails when a mine is 5 km from the stuck ship): guns off, the
--                   autopilot to the protected object until it is within M.BOT_GUARD_LEASH_BACK
--           beyond  the target is more than M.BOT_GUARD_LEASH from the protected object: not chased at first (it
--                   held, and readings without progress count); after M.BOT_TRY_READINGS such readings another target
--                   of the group with a clear line within the leash, else the target itself: fought when near, else
--                   approached by the autopilot (the leash above still brings the ship back)
--           fire    guns only while the line is clear (below), else hold
--   reach   a watch or a fight whose objective target is not near (or a fight objective the fight case above does
--           not name, such as kill): the targeting reader's pick (the nearest of the objective's targets to fight;
--           under a protect step a hostile one) within M.BOT_FIGHT_RANGE of the player's ship and within the leash of
--           the protected object is fought instead, with the line check (row guard_pick_<id>, or guard_objective_<id>
--           under a protect step). Nothing in reach: the rule stands aside, and the approach (300) flies to the far
--           objective target with the guns off until a target is in reach, near, or the leash is due.
--   attack  an objective of type 'attack' on a ship that does not read hostile, near (GM_RetrieveItem's own-faction
--           miner): X4's MinHull cue keeps the target's hull at M.BOT_GUARD_MIN_HULL percent at least (a health cheat,
--           so the hit that drops the item never kills it) and the guns keep firing until the objective moves on (the
--           drop wants shield and hull both low: steady fire keeps the shield down). Hostile attack targets are left
--           to the fight, boarding and claim rules: scenario_combat.xml's destroyers carry the MD's own min hull of
--           100 ('initially invulnerable'), which the cue would overwrite.
-- The guard's situation, M.guard_owns(ctx) (whether or not a guard rule answers the reading now): the protected object
-- present (ctx.guard_present) and, for a target object, a watch or a fight above at any distance, or any pick of the
-- targeting reader; for an objective without a target object, the hunt's prey within M.BOT_GUARD_LEASH of the
-- protected object, or the protected object itself as the prey. The rules that would fire there without the line check
-- stand aside in it by their when(): targeting (250), subtarget for a ship target (246), subtarget_standoff (248) and
-- the hunt (90). The order alone did not keep the line check: the review of 24 Nov (a mocked probe of GM_Rescue_Ship's
-- mines step, the friendly fire seen live on 23 Nov) had targeting fire at a mine 150 m from the stuck ship while the
-- objective's first mine was beyond the fight range.
-- Rule guard_prey (order 89, before the hunt at 90, whose readings these are): the hunt's prey within M.BOT_GUARD_LEASH
-- of the protected object is fought with the line check within M.BOT_FIGHT_RANGE and flown to with the guns off
-- farther out (row guard_prey_<id>); the protected object itself as the prey: guns off, still. Its act records the prey
-- in ctx.state.hunt_prey, as the hunt's does, for the collect reader's loot window after a kill.
-- The line is clear unless the protected object is within M.BOT_GUARD_CLEARANCE of the target, or inside the aim cone
-- (M.BOT_GUARD_CONE_DEGREES around the line from the player's ship to the target, as far as M.BOT_GUARD_BEYOND behind
-- the target: shots that miss fly on). Within M.BOT_GUARD_CLOSE_RANGE of the protected object the clearance and the
-- cone are wider (M.BOT_GUARD_CLOSE_CLEARANCE, M.BOT_GUARD_CLOSE_CONE_DEGREES): the guns fire on between two readings,
-- so a close target has less room to cross the line. The cone is read from three distances (ship-target,
-- ship-protected, target-protected) by the law of cosines: no positions are needed.
-- Feedback: a hold that leaves the progress where it was for M.BOT_TRY_READINGS readings tries the next way: another
-- target of the objective's group whose line is clear (GetMissionIDObjectiveTarget 1..numTargets); none clear, it holds.
-- The rule's own state (leash flight, held readings, the MinHull target) is ctx.state.guard_rule, reset per mission.
--
-- Calls (each captured as a person's input): SetSofttarget, StartAutoPilot and StopAutoPilot (ctx.close_in), the guns
-- (ctx.guns: gate.pilot_aim_script), the throttle taps (ctx.close_in, ctx.tap: gate.pilot_stock_inject) and the MinHull
-- cheat (ctx.cheat: AddUITriggeredEvent, MD cue MinHull of native_gate_ui_replay.xml). Reads only otherwise.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { UniverseID attacker; double time; const char* method; } LastAttackerInfo;',
  'LastAttackerInfo GetLastAttackInfo(UniverseID destructibleid);',
  'typedef struct { const char* text; const char* actiontext; const char* detailtext; int step; bool failed; bool completedoutofsequence; } MissionObjectiveStep3;',
  'MissionObjectiveStep3 GetMissionObjectiveStep3(uint64_t missionid, size_t objectiveIndex);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_GUARD_WORDS_PROTECT={rescue=true,protect=true}
-- objective types (GetActiveObjectiveType) of a fight near the protected object ('' when X4 names none)
M.BOT_GUARD_FIGHT_OBJECTIVES={destroy=true,attack=true,['']=true}
-- objective types that fly to the protected object (remembered there, watched there)
M.BOT_GUARD_REACH_OBJECTIVES={flyto=true,['']=true}
M.BOT_GUARD_CLEARANCE=300        -- metres: the protected object this near the target: no fire
M.BOT_GUARD_CONE_DEGREES=15      -- degrees: half the aim cone around the line from the player's ship to the target
M.BOT_GUARD_CLOSE_RANGE=1500     -- metres: the player's ship this near the protected object: the wider margins below
M.BOT_GUARD_CLOSE_CLEARANCE=400  -- metres: the clearance there
M.BOT_GUARD_CLOSE_CONE_DEGREES=20 -- degrees: the half cone there
M.BOT_GUARD_BEYOND=2000          -- metres: a protected object this much farther than the target is still in the line
M.BOT_GUARD_LEASH=4000           -- metres from the protected object (GM_Rescue_Ship fails a mine 5 km from it)
M.BOT_GUARD_LEASH_BACK=2000      -- metres: the leash flight ends this near the protected object
M.BOT_GUARD_ATTACK_RECENT=30     -- seconds: an attack on the protected object this recent names its attacker
M.BOT_GUARD_MIN_HULL=5           -- percent: the MinHull cheat's floor on a ship to damage to a threshold
M.BOT_GUARD_HULL_FLOOR=8         -- percent: below every drop threshold of GM_RetrieveItem (90, 75, 50, 25, 10)
-- The factions searched for hostile ships near the protected object: the hunt rule's list when it is loaded, else this
-- copy of it (isenemy decides).
M.BOT_GUARD_FACTIONS={'xenon','khaak','scaleplate','buccaneers','yaki','fallensplit','loanshark','smuggler','scavenger',
 'outlaw','criminal','holyorderfanatic','alliance','antigone','argon','boron','court','freesplit','hatikvah','holyorder',
 'kaori','ministry','paranid','pioneers','split','teladi','terran','trinity'}

-- ---------------------------------------------------------------------------------------------------------------------
-- Reading what is protected.

-- Whether an object is player-owned (false when X4 cannot say).
local function player_owned(ctx,object_lua)
 local ok,owned=pcall(ctx.env.GetComponentData,object_lua,'isplayerowned')
 return ok and owned==true
end

-- Whether the mission's briefing has a protect step (English action or step text), read once per mission and number
-- of steps.
local function briefing_protects(ctx)
 local state=ctx.state
 local steps=ctx.objective_steps or 0
 local key=ctx.mission.id..':'..steps
 if state.guard_briefing_key==key then
  return state.guard_briefing_protect==true
 end
 state.guard_briefing_key=key
 state.guard_briefing_protect=false
 for index=1,steps do
  local ok,step=pcall(ctx.C.GetMissionObjectiveStep3,ctx.mid,index)
  if ok and step~=nil then
   local action=step.actiontext~=nil and ffi.string(step.actiontext) or ''
   local text=step.text~=nil and ffi.string(step.text) or ''
   if (action..' '..text):lower():find('protect',1,true) then
    state.guard_briefing_protect=true
    break
   end
  end
 end
 return state.guard_briefing_protect
end

-- Whether this reading's objective target is an object the mission protects.
function M.guard_protects(ctx)
 if ctx.kind~='object' or ctx.class=='mine' then
  return false
 end
 if ctx.target_id==ctx.plain(ctx.ship) or player_owned(ctx,ctx.target_lua) then
  return false
 end
 local objective_type=ctx.objective_type or ''
 if objective_type=='protect' then
  return true
 end
 if not M.BOT_GUARD_REACH_OBJECTIVES[objective_type] or ctx.class~='ship' then
  return false
 end
 if ctx.any(ctx.words,M.BOT_GUARD_WORDS_PROTECT) then
  return true
 end
 return ctx.enemy~=true and briefing_protects(ctx)
end

-- A distance between two objects in metres, -1 when X4 gives none.
local function distance_between(ctx,first,second)
 local ok,distance=pcall(ctx.C.GetDistanceBetween,first,second)
 if not ok then
  return -1
 end
 return tonumber(distance) or -1
end

-- Whether two objects are in one sector (their sector IDs read alike).
local function same_sector(ctx,first_lua,second_lua)
 local ok,first_sector=pcall(ctx.env.GetComponentData,first_lua,'sectorid')
 local ok2,second_sector=pcall(ctx.env.GetComponentData,second_lua,'sectorid')
 return ok and ok2 and first_sector~=nil and tostring(first_sector)==tostring(second_sector)
end

M.reader{name='guard',order=20,read=function(ctx)
 ctx.guard_present=false
 ctx.guard_ship_distance=-1
 ctx.guard_target_distance=-1
 if not M.reading(ctx) then
  return
 end
 local state=ctx.state
 if state.guard_mission~=ctx.mission.id then
  state.guard_mission=ctx.mission.id
  state.guard_protected=nil
  state.guard_class=nil
 end
 if M.guard_protects(ctx) then
  state.guard_protected=ctx.target_id
  state.guard_class=ctx.class
 end
 ctx.guard_present=false
 ctx.guard_ship_distance=-1
 ctx.guard_target_distance=-1
 local digits=state.guard_protected
 if not digits or not ctx.has_ship then
  return
 end
 local protected_id=ctx.u64(digits)
 local protected_lua=ctx.lua_id(digits)
 -- the player flies it, or has claimed it: nothing to guard any more
 if digits==ctx.plain(ctx.ship) or player_owned(ctx,protected_lua) then
  state.guard_protected=nil
  state.guard_class=nil
  return
 end
 ctx.guard_protected=digits
 ctx.guard_protected_id=protected_id
 ctx.guard_protected_lua=protected_lua
 ctx.row_extra[#ctx.row_extra+1]='guard='..digits
 -- a destroyed object is of no class any more
 if not ctx.C.IsComponentClass(protected_id,state.guard_class) then
  return
 end
 if not same_sector(ctx,ctx.lua_id(ctx.ship),protected_lua) then
  return
 end
 ctx.guard_present=true
 ctx.guard_ship_distance=distance_between(ctx,ctx.ship,protected_id)
 if ctx.kind=='object' and ctx.target_id~=digits then
  ctx.guard_target_distance=distance_between(ctx,ctx.target,protected_id)
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The line of fire.

-- Why a shot at a target would endanger the protected object ('near_target', 'in_line'), or nil when the line is
-- clear. ship_to_target, ship_to_protected, target_to_protected: metres (-1 unknown).
function M.guard_blocked(ship_to_target,ship_to_protected,target_to_protected)
 local close=ship_to_protected>=0 and ship_to_protected<M.BOT_GUARD_CLOSE_RANGE
 local clearance=close and M.BOT_GUARD_CLOSE_CLEARANCE or M.BOT_GUARD_CLEARANCE
 local cone=close and M.BOT_GUARD_CLOSE_CONE_DEGREES or M.BOT_GUARD_CONE_DEGREES
 if target_to_protected>=0 and target_to_protected<clearance then
  return 'near_target'
 end
 if ship_to_target<=0 or ship_to_protected<=0 or target_to_protected<0 then
  return nil
 end
 if ship_to_protected>ship_to_target+M.BOT_GUARD_BEYOND then
  return nil
 end
 -- the angle at the player's ship between the target and the protected object (law of cosines)
 local cosine=(ship_to_target^2+ship_to_protected^2-target_to_protected^2)/(2*ship_to_target*ship_to_protected)
 if cosine>=math.cos(math.rad(cone)) then
  return 'in_line'
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the rule takes (reads only).

-- The rule's own state of this mission, or nil (when() only reads it).
local function rule_state_now(ctx)
 local rule=ctx.state.guard_rule
 if rule and rule.mission==ctx.mission.id then
  return rule
 end
 return nil
end

-- The objective's target is the protected object and the objective protects it or flies to it (at any distance).
local function watch_situation(ctx)
 if not ctx.guard_present or ctx.target_id~=ctx.guard_protected then
  return false
 end
 local objective_type=ctx.objective_type or ''
 if objective_type=='protect' then
  return true
 end
 if not M.BOT_GUARD_REACH_OBJECTIVES[objective_type] then
  return false
 end
 return ctx.any(ctx.words,M.BOT_GUARD_WORDS_PROTECT) or ctx.state.guard_briefing_protect==true
end

-- The watch: that, near the protected object.
local function watch_due(ctx)
 return ctx.near==true and watch_situation(ctx)
end

-- A fight next to the protected object: a destroy, attack or unnamed objective on a mine, a hostile ship or a fight
-- target of the mission's words; never a lockbox (subtarget_lockbox shoots its locks, a destroyed box fails the
-- mission).
local function fight_target(ctx)
 if not ctx.guard_present or ctx.target_id==ctx.guard_protected or ctx.class=='lockbox' then
  return false
 end
 if not M.BOT_GUARD_FIGHT_OBJECTIVES[ctx.objective_type or ''] then
  return false
 end
 if ctx.class=='mine' or (ctx.class=='ship' and ctx.enemy==true) then
  return true
 end
 return ctx.fight==true and M.BOT_FIGHT_CLASSES[ctx.class]==true
end

-- The targeting reader's pick (native_gate_bot_targeting.lua: the nearest of the objective's targets to fight; under a
-- protect step a hostile one) as prey: in the player's sector, neither the protected object nor a lockbox, within the
-- leash of the protected object and, when range is given, within range metres of the player's ship. {digits, id, lua,
-- distance, gap, why ('objective' under a protect step, else 'pick')}, or nil.
local function pick_prey(ctx,range)
 local pick=ctx.targeting_pick
 if type(pick)~='table' or not pick.same or pick.digits==ctx.guard_protected or pick.class=='lockbox' then
  return nil
 end
 if range and (pick.distance<0 or pick.distance>range) then
  return nil
 end
 local gap=distance_between(ctx,pick.id,ctx.guard_protected_id)
 if gap<0 or gap>M.BOT_GUARD_LEASH then
  return nil
 end
 return {digits=pick.digits,id=pick.id,lua=pick.lua,distance=pick.distance,gap=gap,
  why=ctx.targeting_guard and 'objective' or 'pick'}
end

-- The hunt's prey (an objective without a target object: native_gate_bot_hunt.lua's reader) as the guard sees it:
-- {protected=true} when it is the protected object, {digits, id, lua, distance, gap} when it is within the leash of the
-- protected object, else nil (the hunt's: no line of fire near the protected object to keep).
local function hunt_prey(ctx)
 local prey=ctx.hunt_prey
 if type(prey)~='table' or not ctx.guard_present then
  return nil
 end
 if prey.digits==ctx.guard_protected then
  return {digits=prey.digits,protected=true}
 end
 local gap=distance_between(ctx,prey.id,ctx.guard_protected_id)
 if gap<0 or gap>M.BOT_GUARD_LEASH then
  return nil
 end
 return {digits=prey.digits,id=prey.id,lua=prey.lua,distance=prey.distance,gap=gap}
end

-- Whether the reading is the guard's situation (see the header), whether or not a guard rule answers it now: the rules
-- that fire without the line check stand aside in it (targeting, subtarget's ship targets, subtarget_standoff, the
-- hunt).
function M.guard_owns(ctx)
 if not ctx.guard_present or not ctx.has_ship then
  return false
 end
 if ctx.kind=='object' then
  return watch_situation(ctx) or fight_target(ctx) or ctx.targeting_pick~=nil
 end
 if ctx.kind=='place' then
  return hunt_prey(ctx)~=nil
 end
 return false
end

-- The leash: due when the player's ship is beyond it (or still flying back inside it).
local function leash_due(ctx)
 local distance=ctx.guard_ship_distance
 if distance>M.BOT_GUARD_LEASH then
  return true
 end
 local rule=rule_state_now(ctx)
 return rule~=nil and rule.leashing==true and distance>M.BOT_GUARD_LEASH_BACK
end

-- A target that has gone beyond the leash of the protected object.
local function beyond_leash(ctx)
 return ctx.guard_target_distance>M.BOT_GUARD_LEASH
end

-- Whether the objective asks to damage this ship (to a threshold) and it is within the fight's range: an attack
-- objective on a ship that does not read hostile.
local function attack_due(ctx)
 if ctx.objective_type~='attack' or ctx.class~='ship' or ctx.enemy==true then
  return false
 end
 return ctx.same_sector and ctx.distance>=0 and ctx.distance<=M.BOT_FIGHT_RANGE
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The ways.

-- The rule's own state of this mission, made or reset when the mission changes.
local function rule_state(ctx)
 local rule=rule_state_now(ctx)
 if not rule then
  rule={mission=ctx.mission.id,leashing=false,held=0,progress=nil,floor_target=nil}
  ctx.state.guard_rule=rule
 end
 return rule
end

-- A reading held without fire: the count of such readings since the progress last moved.
local function count_held(ctx)
 local rule=rule_state(ctx)
 if rule.progress~=ctx.progress then
  rule.progress=ctx.progress
  rule.held=0
 end
 rule.held=rule.held+1
 return rule.held
end

-- A reading that fires: progress moved resets the held count.
local function note_progress(ctx)
 local rule=rule_state(ctx)
 if rule.progress~=ctx.progress then
  rule.progress=ctx.progress
  rule.held=0
 end
end

-- Soft target an object once (the fight rule's state.target, so the two never ask twice for one target). A new target
-- drops the close-in's last distance, which was the last target's (as targeting's per-target reset does: from the
-- group's pick to the objective's own target, a farther one read as falling behind and turned the ship back).
local function soft_target(ctx,digits)
 if ctx.state.target~=digits then
  ctx.state.target=digits
  ctx.state.fight_distance=nil
  ctx.C.SetSofttarget(ctx.u64(digits),'')
 end
end

-- Guns off and the throttle back by one tap (no closing in on a target next to the protected object): the module's
-- ctx.brake(), which takes back one of close_in's accelerate taps.
local function hold(ctx)
 ctx.guns(false)
 ctx.brake()
end

-- Back to the protected object by the autopilot; guns off.
local function fly_back(ctx)
 local state=ctx.state
 local digits=ctx.guard_protected
 ctx.guns(false)
 rule_state(ctx).leashing=true
 if not ctx.C.IsAutoPilotActive() or state.follow~=digits then
  state.follow=digits
  ctx.env.StartAutoPilot(ctx.guard_protected_lua)
  return 'guard leash back to='..digits..' distance='..math.floor(ctx.guard_ship_distance)
 end
 return 'guard leash flying to='..digits..' distance='..math.floor(ctx.guard_ship_distance)
end

-- Another target of the objective's group whose line is clear and which is within the leash of the protected object:
-- {digits, id, lua, distance, gap} or nil.
local function clear_alternative(ctx)
 local count=ctx.num_targets or 0
 for index=1,count do
  local ok,candidate=pcall(ctx.C.GetMissionIDObjectiveTarget,ctx.mid,index)
  local digits=ok and ctx.plain(candidate) or '0'
  if digits~='0' and digits~=ctx.target_id and digits~=ctx.guard_protected then
   local id=ctx.u64(digits)
   local to_target=distance_between(ctx,ctx.ship,id)
   local gap=distance_between(ctx,id,ctx.guard_protected_id)
   local blocked=M.guard_blocked(to_target,ctx.guard_ship_distance,gap)
   if to_target>=0 and gap>=0 and gap<=M.BOT_GUARD_LEASH and not blocked then
    return {digits=digits,id=id,lua=ctx.lua_id(digits),distance=to_target,gap=gap}
   end
  end
 end
 return nil
end

-- Close in and fire at a target whose line is clear.
local function fire_at(ctx,prey,label)
 note_progress(ctx)
 soft_target(ctx,prey.digits)
 local moved=ctx.close_in(prey.lua,prey.distance)
 ctx.guns(true)
 return label..' '..prey.digits..' '..moved..' fire gap='..math.floor(prey.gap)
end

-- Fire at a target while the line is clear; held, after M.BOT_TRY_READINGS readings without progress, another target
-- of the group with a clear line. prey: {digits, id, lua, distance, gap (metres to the protected object, -1 unknown)}.
local function engage(ctx,prey,label)
 local blocked=nil
 if ctx.guard_present then
  blocked=M.guard_blocked(prey.distance,ctx.guard_ship_distance,prey.gap)
 end
 if not blocked then
  return fire_at(ctx,prey,label)
 end
 local held=count_held(ctx)
 local other=nil
 if held>M.BOT_TRY_READINGS then
  other=clear_alternative(ctx)
 end
 if other then
  return fire_at(ctx,other,label..' other')
 end
 soft_target(ctx,prey.digits)
 hold(ctx)
 return label..' '..prey.digits..' hold '..blocked..' gap='..math.floor(prey.gap)..' held='..held
end

-- To a target by the autopilot with the guns off (asked again only when it stopped or flies elsewhere).
local function approach(ctx,prey,label)
 local state=ctx.state
 ctx.guns(false)
 if not ctx.C.IsAutoPilotActive() or state.follow~=prey.digits then
  state.follow=prey.digits
  ctx.env.StartAutoPilot(prey.lua)
  return label..' approach '..prey.digits
 end
 return label..' approaching '..prey.digits
end

-- The objective's target has gone beyond the leash: held at first; after M.BOT_TRY_READINGS readings without progress
-- another target of the group within the leash, else this one (fought when near, else approached by the autopilot:
-- the leash brings the ship back when it goes too far).
local function beyond(ctx)
 local held=count_held(ctx)
 local gap=math.floor(ctx.guard_target_distance)
 if held<=M.BOT_TRY_READINGS then
  hold(ctx)
  return 'guard leash target_beyond='..gap..' held='..held
 end
 local other=clear_alternative(ctx)
 if other then
  return fire_at(ctx,other,'guard leash target_beyond='..gap..' other')
 end
 local prey={digits=ctx.target_id,id=ctx.target,lua=ctx.target_lua,distance=ctx.distance,gap=ctx.guard_target_distance}
 if ctx.near then
  return engage(ctx,prey,'guard leash target_beyond='..gap..' near')
 end
 return approach(ctx,prey,'guard leash target_beyond='..gap)
end

-- The attacker of the protected object: X4's last attack on it, recent and not by a player-owned object, within the
-- leash; else the nearest hostile ship within the leash of it. {digits, id, lua, distance, gap, why} or nil.
function M.guard_attacker(ctx)
 local env=ctx.env
 local C=ctx.C
 local protected_id=ctx.guard_protected_id
 local own_digits=ctx.plain(ctx.ship)
 local function candidate(id)
  local digits=ctx.plain(id)
  if digits=='0' or digits==own_digits or digits==ctx.guard_protected then
   return nil
  end
  if not C.IsComponentClass(id,'ship') then
   return nil
  end
  local lua=ctx.lua_id(digits)
  if player_owned(ctx,lua) then
   return nil
  end
  local gap=distance_between(ctx,id,protected_id)
  if gap<0 or gap>M.BOT_GUARD_LEASH then
   return nil
  end
  return {digits=digits,id=id,lua=lua,distance=distance_between(ctx,ctx.ship,id),gap=gap}
 end
 local ok,info=pcall(C.GetLastAttackInfo,protected_id)
 local now_ok,now=pcall(env.GetCurTime)
 if ok and info~=nil and now_ok and tonumber(now) then
  local attacked_at=tonumber(info.time) or -1
  if attacked_at>=0 and attacked_at+M.BOT_GUARD_ATTACK_RECENT>=tonumber(now) then
   local found=candidate(info.attacker)
   if found then
    found.why='attacked'
    return found
   end
  end
 end
 local sector_ok,sector=pcall(env.GetComponentData,ctx.guard_protected_lua,'sectorid')
 if not sector_ok or not sector then
  return nil
 end
 local best=nil
 for _,faction in ipairs(M.BOT_HUNT_FACTIONS or M.BOT_GUARD_FACTIONS) do
  local found,objects=pcall(env.GetContainedObjectsByOwner,faction,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local read,enemy=pcall(env.GetComponentData,object,'isenemy')
   if read and enemy==true then
    local prey=candidate(ctx.u64(ctx.plain(env.ConvertIDTo64Bit(object))))
    if prey and (not best or prey.gap<best.gap) then
     best=prey
    end
   end
  end
 end
 if best then
  best.why='hostile'
 end
 return best
end

-- A hostile target of the protect objective itself, within the leash of the protected object: the targeting reader's
-- pick (native_gate_bot_targeting.lua; under a protect step it picks hostile targets only), or nil.
local function objective_attacker(ctx)
 if not ctx.targeting_guard then
  return nil
 end
 return pick_prey(ctx)
end

-- The target is the protected object: its attacker instead (X4's last one first, then the objective's own hostile
-- target, then the nearest hostile ship near it), or a wait by it.
local function watch(ctx)
 local prey=M.guard_attacker(ctx)
 if not prey or prey.why~='attacked' then
  prey=objective_attacker(ctx) or prey
 end
 if prey then
  return engage(ctx,prey,'guard '..prey.why)
 end
 ctx.settle()
 return 'guard watch '..ctx.guard_protected..' distance='..math.floor(ctx.distance)
end

-- An attack objective: the MinHull floor once per target, then steady fire until the objective moves on (the item drops
-- on a hit while both shield and hull are low; a pause would let the shield come back).
local function attack(ctx)
 local rule=rule_state(ctx)
 local cheated=''
 if rule.floor_target~=ctx.target_id then
  rule.floor_target=ctx.target_id
  ctx.cheat('MinHull',{ship=ctx.target_lua,hull=M.BOT_GUARD_MIN_HULL})
  cheated=' min_hull='..M.BOT_GUARD_MIN_HULL
 end
 local ok,hull,shield=pcall(ctx.env.GetComponentData,ctx.target_lua,'hullpercent','shieldpercent')
 hull=ok and tonumber(hull) or nil
 shield=ok and tonumber(shield) or nil
 local reading='hull='..(hull and math.floor(hull) or '?')..' shield='..(shield and math.floor(shield) or '?')
 if hull and hull<=M.BOT_GUARD_HULL_FLOOR then
  reading=reading..' floor'
 end
 local prey={digits=ctx.target_id,id=ctx.target,lua=ctx.target_lua,distance=ctx.distance,
  gap=ctx.guard_present and ctx.guard_target_distance or -1}
 return engage(ctx,prey,'guard attack '..reading)..cheated
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

M.rule{name='guard',order=245,
 when=function(ctx)
  if ctx.kind~='object' or not ctx.has_ship then
   return false
  end
  if watch_due(ctx) then
   return true
  end
  if fight_target(ctx) and (ctx.near or leash_due(ctx) or beyond_leash(ctx)) then
   return true
  end
  if attack_due(ctx) then
   return true
  end
  -- the rest of its situation: a target in reach, else the approach flies with the guns off (targeting, subtarget and
  -- subtarget_standoff stand aside by M.guard_owns)
  return M.guard_owns(ctx) and pick_prey(ctx,M.BOT_FIGHT_RANGE)~=nil
 end,
 act=function(ctx)
  if watch_due(ctx) then
   rule_state(ctx).leashing=false
   return watch(ctx)
  end
  local fight=fight_target(ctx)
  if fight then
   if leash_due(ctx) then
    return fly_back(ctx)
   end
   rule_state(ctx).leashing=false
   if beyond_leash(ctx) then
    return beyond(ctx)
   end
  end
  if attack_due(ctx) then
   return attack(ctx)
  end
  if fight and ctx.near then
   local prey={digits=ctx.target_id,id=ctx.target,lua=ctx.target_lua,distance=ctx.distance,
    gap=ctx.guard_target_distance}
   return engage(ctx,prey,'guard target')
  end
  -- the objective's target out of reach: the nearest of its group in reach, by the same line check
  local prey=pick_prey(ctx,M.BOT_FIGHT_RANGE)
  return engage(ctx,prey,'guard '..prey.why)
 end}

-- The hunt's prey near the protected object (an objective without a target object): see the header.
M.rule{name='guard_prey',order=89,
 when=function(ctx)
  return ctx.kind=='place' and M.guard_owns(ctx)
 end,
 act=function(ctx)
  local prey=hunt_prey(ctx)
  if prey.protected then
   ctx.settle()
   return 'guard prey '..prey.digits..' protected'
  end
  -- the hunt's record of what it fights: the collect reader opens its loot window when this prey leaves the world
  ctx.state.hunt_prey=ctx.hunt_prey
  if prey.distance<0 or prey.distance>M.BOT_FIGHT_RANGE then
   return approach(ctx,prey,'guard prey')
  end
  return engage(ctx,prey,'guard prey')
 end}
