-- Fight targeting (a reader and a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog fight_targeting
-- of the 23 Nov mission sweep). A person who is to destroy a group looks at the HUD's marks and shoots the nearest one
-- first, sticks with it until it is gone, and starts each new one afresh; a pilot to kill is shot in his ship. So does
-- the bot:
--   reader targeting (order 20, after the objective reader at 10: it reads ctx.objective_step/type):
--     ctx.targeting_opposing  the mission's opposing faction (GetMissionIDDetails opposingFaction, as the map's mission
--                             context menu reads it), or the faction the active step's encyclopedia link names; nil
--     ctx.targeting_macro     the macro the active step's encyclopedia link names (a ship class to hunt), or nil
--     ctx.targeting_pick      for a target object: the nearest of ALL the objective's targets that is to be fought
--                             (GetMissionIDObjectiveTarget(mid, 1..numTargets); the built-ins read index 1 only, and the
--                             bot crossed a minefield back and forth, live 23 Nov), a person resolved to the ship he sits
--                             in (GetContextByClass(npc, 'ship'): GM_Assassinate's target is the pilot), kept while it is
--                             not more than M.TARGETING_KEEP farther than the nearest (no flipping between two)
--     ctx.targeting_count     how many of the objective's targets are to be fought
--     ctx.targeting_guard     the active objective keeps its targets alive (protect, defend, guard, escort: md
--                             RML_Protect_Object puts objective.protect on the friendly objects and the attackers under
--                             a separate objective.destroy); there only hostile targets (isenemy) and mines of a guard
--                             mission are picked, whatever the mission's type words say (we_distress_call is
--                             missiontype.fight with objective.protect)
--     row words: opp=<faction> when one is named; pick=<index>/<targets read>[:person] when a pick is made
--   rule targeting (order 250: after undock 200, which takes the ship out of a station first; before approach 300 and
--     fight 400, which would fly to and shoot target 1 only, and talk to a pilot at the npc rule 600): a fight objective
--     that lists more than one target, a person to kill, or a patrol's group of ships (the ship targets of objective.patrol
--     are the group $Enemies, shot whatever their relation: GM_Patrol 2's pirates are mostly not hostile to the player).
--     Once it fought in a mission it keeps that mission's fights to the last target, while the active objective is a
--     fight (the reader drops the latch on any other objective, so it never carries a fight into a protect step). It
--     answers through M.targeting_engage, which the hunt (native_gate_bot_hunt.lua, owned by this behaviour) uses too.
--   rule targeting_hold (order 260: after targeting, which shoots a hostile among a protect step's targets, before
--     approach 300 and fight 400): a protect, defend, guard or escort step whose target near the ship is not hostile
--     while the mission's fight words would make the built-in fight (400) shoot it: guns off, match speed off, still.
--     A stopgap: the guard (backlog hold_fire, native_gate_bot_guard.lua, order 245) answers the protect steps it reads
--     first (it watches the protected object and fights its attackers with a line check); this rule keeps the defend,
--     guard and escort steps nobody else takes.
--   The behaviours for the same missions answer first with orders below 250 (the bot's rules table,
--     docs/MISSION-BOT-RULES.md): fight_station (station_fight 240, GM_Destroy_Objects steps 5/6), escort_defend
--     (escort 240, the attackers of an escort), hold_fire (guard 245) and fight_subtargets (subtarget 246,
--     subtarget_lockbox 247, subtarget_standoff 248: GM_Destroy_Objects step 4, lockboxes, rigged fields, big hulls).
--     The order is not enough for the guard: its when() takes only targets in its reach, so rule targeting also stands
--     aside in the guard's whole situation (M.guard_owns of native_gate_bot_guard.lua: any pick while a protected
--     object is in the player's sector). Every pick there is fought with the guard's line check, and out of the
--     guard's reach the approach (300) flies with the guns off (the review's mocked probe of 24 Nov, GM_Rescue_Ship:
--     this rule fired at a mine 150 m from the stuck ship, the nearest of the group, while the objective's first mine
--     was beyond the fight range).
-- M.targeting_engage(ctx, prey, label): the fight on one target, per target:
--   a new target: SetSofttarget (a click, captured), and the close-in's state of the last one is dropped (B.taps,
--   B.fight_distance: live 23 Nov, the next mine began with taps=2 and a spurious turn_back from the last one's distance)
--   farther than M.BOT_FIGHT_RANGE or in another sector: the autopilot to it (StartAutoPilot, captured), guns off, and
--   the close-in's last distance forgotten (a turn_back measured against a reading before the flight was spurious)
--   within M.TARGETING_MATCH_RANGE of a ship: match speed (input state 0x5b held, the stock key's state; captured with
--   the flight keys, read per scope: presentation/ui/replay/ui_replay.h) so that a fleeing trader stays in the guns' reach; the hold
--   rides the bot's own throttle-key slot (B.key), so a throttle tap, the hold's end (two reading intervals after the
--   last reading that renewed it) and the bot's stop all let it go
--   otherwise: the close-in by the throttle keys (ctx.close_in), guns on (aim assist)
--   feedback: in fight range, M.TARGETING_STALE readings in which neither the target's hull+shield fell nor the
--   objective's progress moved are followed by the next way: (1) target it again and let the autopilot turn the ship
--   onto it; (2) leave it for M.TARGETING_SKIP readings and take the next nearest (only when there is another; with
--   none, way 1 again)
-- Lockstep: every world-changing call here is a call the UI replay captures (SetSofttarget, StartAutoPilot,
-- StopAutoPilot, pilot_stock_inject for the match key, pilot_aim_script through ctx.guns, the throttle taps through
-- ctx.close_in); everything else is a read.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);'}) do
 pcall(ffi.cdef,line)
end

M.TARGETING_MAX=40            -- objective targets read at most (a minefield has up to 20)
M.TARGETING_KEEP=1000         -- metres: the current target stays while it is at most this much farther than the nearest
M.TARGETING_MATCH_RANGE=700   -- metres: nearer than this to a ship, match its speed (and no throttle taps)
M.TARGETING_MATCH_KEY=0x5b    -- the input state of match speed (MATCH_SPEED, the state family)
M.TARGETING_HOLD_FIRST=300    -- ticks the match key is held before the reading interval is known
M.TARGETING_HOLD_LEAST=30     -- ticks the match key is held at least
M.TARGETING_STALE=8           -- readings in fight range without damage or progress before the next way
M.TARGETING_HURT=0.5          -- hull+shield percent points: less than this is no damage
M.TARGETING_SKIP=30           -- readings a target given up is left alone
-- objective types (GetActiveObjectiveType) whose targets are fought; '' (X4 names none) too
M.TARGETING_OBJECTIVES={'destroy','kill','attack','fight','patrol'}
-- objective types whose targets are kept alive: only hostile ones among them are fought
M.TARGETING_GUARD_OBJECTIVES={'protect','defend','guard','escort'}

local function same_id(first,second)
 return first~=nil and second~=nil and (first==second or tostring(first)==tostring(second))
end

local function objective_in(kind,list)
 for _,word in ipairs(list) do
  if kind:find(word,1,true) then
   return true
  end
 end
 return false
end

-- Whether the active objective keeps its targets alive (protect, defend, guard, escort).
function M.targeting_guard_objective(ctx)
 local kind=tostring(ctx.objective_type or ''):lower()
 return kind~='' and objective_in(kind,M.TARGETING_GUARD_OBJECTIVES)
end

-- Whether the active objective is one to fight in ('' when X4 names none).
function M.targeting_fight_objective(ctx)
 local kind=tostring(ctx.objective_type or ''):lower()
 if kind=='' then
  return true
 end
 return objective_in(kind,M.TARGETING_OBJECTIVES) and not objective_in(kind,M.TARGETING_GUARD_OBJECTIVES)
end

-- A target given up (per-target feedback) is left alone until its reading; the list is the mission's.
function M.targeting_skipped(ctx,digits)
 local state=ctx.state
 if state.targeting_skip_mission~=ctx.mission.id then
  state.targeting_skip_mission=ctx.mission.id
  state.targeting_skip={}
 end
 local until_reading=state.targeting_skip[digits]
 return until_reading~=nil and (ctx.readings or 0)<until_reading
end

-- The match key: held from this reading for two reading intervals (renewed by each reading that matches), so that it
-- ends by itself when no reading renews it.
local function hold_ticks(ctx)
 local state=ctx.state
 local interval=state.targeting_interval or M.TARGETING_HOLD_FIRST
 return math.max(M.TARGETING_HOLD_LEAST,2*interval)
end
local function match_on(ctx)
 local state=ctx.state
 local gate=ctx.tools.gate
 if state.key~=M.TARGETING_MATCH_KEY then
  if state.key then
   gate.pilot_stock_inject('state',state.key,0)
  end
  gate.pilot_stock_inject('state',M.TARGETING_MATCH_KEY,1)
  state.key=M.TARGETING_MATCH_KEY
 end
 state.key_until=(ctx.tick or 0)+hold_ticks(ctx)
end
local function match_off(ctx)
 local state=ctx.state
 if state.key==M.TARGETING_MATCH_KEY then
  ctx.tools.gate.pilot_stock_inject('state',state.key,0)
  state.key=nil
 end
end
M.targeting_match_off=match_off

-- hull+shield of a target (percent points), nil when it cannot be read
local function damage_of(ctx,target_lua)
 local ok,hull,shield=pcall(ctx.env.GetComponentData,target_lua,'hullpercent','shieldpercent')
 if not ok or tonumber(hull)==nil then
  return nil
 end
 return tonumber(hull)+(tonumber(shield) or 0)
end

-- The per-target feedback in fight range: nil while the fight moves (damage or progress), else the next way's words.
local function feedback(ctx,prey)
 local state=ctx.state
 if state.targeting_progress~=ctx.progress then
  state.targeting_progress=ctx.progress
  state.targeting_stale=0
  return nil
 end
 local damage=damage_of(ctx,prey.lua)
 if damage==nil then
  return nil
 end
 local least=state.targeting_damage
 if least==nil or damage<least-M.TARGETING_HURT then
  state.targeting_damage=damage
  state.targeting_stale=0
  return nil
 end
 state.targeting_stale=state.targeting_stale+1
 if state.targeting_stale<M.TARGETING_STALE then
  return nil
 end
 state.targeting_stale=0
 state.targeting_way=state.targeting_way+1
 if state.targeting_way%2==1 or not prey.others then
  match_off(ctx)
  ctx.C.SetSofttarget(prey.id,'')
  state.fight_distance=nil
  state.follow=prey.digits
  ctx.env.StartAutoPilot(prey.lua)
  ctx.guns(true)
  return 'stale retarget way='..state.targeting_way
 end
 M.targeting_skipped(ctx,prey.digits)
 state.targeting_skip[prey.digits]=(ctx.readings or 0)+M.TARGETING_SKIP
 state.targeting_target=nil
 match_off(ctx)
 ctx.guns(false)
 return 'stale skip way='..state.targeting_way
end

-- The fight on one target: prey={id=<UniverseID>, lua=<Lua ID>, digits, class, distance (-1: another sector),
-- same (in the player's sector), others (another target to take instead)}; label begins the action text.
function M.targeting_engage(ctx,prey,label)
 local state=ctx.state
 local C=ctx.C
 local env=ctx.env
 state.targeting_engaged=ctx.mission.id
 if state.targeting_last_tick and ctx.tick and ctx.tick>state.targeting_last_tick then
  state.targeting_interval=ctx.tick-state.targeting_last_tick
 end
 state.targeting_last_tick=ctx.tick
 if state.targeting_target~=prey.digits then
  state.targeting_target=prey.digits
  -- the close-in's state was the last target's
  state.taps=0
  state.fight_distance=nil
  state.follow=nil
  state.targeting_stale=0
  state.targeting_damage=nil
  state.targeting_way=0
  state.targeting_progress=ctx.progress
  match_off(ctx)
  state.target=prey.digits
  C.SetSofttarget(prey.id,'')
 end
 if not prey.same or prey.distance<0 or prey.distance>M.BOT_FIGHT_RANGE then
  ctx.guns(false)
  match_off(ctx)
  state.fight_distance=nil
  state.targeting_stale=0
  if not C.IsAutoPilotActive() or state.follow~=prey.digits then
   state.follow=prey.digits
   env.StartAutoPilot(prey.lua)
  end
  return label..' approach '..(prey.same and prey.distance>=0 and math.floor(prey.distance) or 'sector')
 end
 local way=feedback(ctx,prey)
 if way then
  return label..' '..way
 end
 local action
 if prey.class=='ship' and prey.distance<=M.TARGETING_MATCH_RANGE then
  if C.IsAutoPilotActive() then
   env.StopAutoPilot()
   state.follow=nil
  end
  state.fight_distance=nil
  match_on(ctx)
  action='match'
 else
  match_off(ctx)
  action=ctx.close_in(prey.lua,prey.distance)
 end
 ctx.guns(true)
 return label..' '..action..' fire'
end

-- One objective target as a candidate to fight, or nil: {id, lua, digits, class, distance, same, person, index}.
-- guard: the objective keeps its targets alive; only hostile ones (and mines of a guard mission) are candidates.
local function candidate(ctx,target,index,own_sector,guard)
 local C=ctx.C
 local env=ctx.env
 local class=ctx.class_of(target)
 local person=false
 if class=='npc' then
  if guard or not M.any(ctx.words,M.BOT_FIGHT_WORDS) then
   return nil
  end
  local ok,ship=pcall(C.GetContextByClass,target,'ship',false)
  if not ok or ship==nil or tonumber(ship)==0 then
   return nil
  end
  target=ship
  class='ship'
  person=true
 end
 if not M.BOT_FIGHT_CLASSES[class] then
  return nil
 end
 local digits=ctx.plain(target)
 if digits==ctx.plain(ctx.ship) or M.targeting_skipped(ctx,digits) then
  return nil
 end
 local lua=ctx.lua_id(target)
 local ok,sector,enemy,owned=pcall(env.GetComponentData,lua,'sectorid','isenemy','isplayerowned')
 if not ok then
  return nil
 end
 if owned==true then
  return nil       -- a player's own ship or station (GM_Assassinate may pick one): a person does not shoot it
 end
 local hostile=enemy==true or (class=='mine' and M.any(ctx.words,M.BOT_GUARD_WORDS))
 local group=(not guard) and ctx.words.patrol and class=='ship' or false
 if guard then
  if not hostile then
   return nil      -- an object to keep alive: the mission's fight words do not count here
  end
 elseif not (M.any(ctx.words,M.BOT_FIGHT_WORDS) or hostile or group) then
  return nil
 end
 local same=same_id(sector,own_sector)
 local distance=same and C.GetDistanceBetween(ctx.ship,target) or -1
 return {id=target,lua=lua,digits=digits,class=class,distance=distance,same=same and distance>=0,person=person,
  index=index,group=group}
end

-- The nearest of the objective's targets to fight (the current one while it is not M.TARGETING_KEEP farther), and how
-- many there are. guard: only hostile targets (see candidate).
function M.targeting_pick(ctx,guard)
 local C=ctx.C
 local count=math.min(math.max(tonumber(ctx.num_targets) or 0,1),M.TARGETING_MAX)
 local ok,own_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok then
  own_sector=nil
 end
 local best
 local current
 local first
 local fightable=0
 for index=1,count do
  local target=C.GetMissionIDObjectiveTarget(ctx.mid,index)
  if target~=nil and tonumber(target)~=0 then
   local found=candidate(ctx,target,index,own_sector,guard)
   if found then
    fightable=fightable+1
    first=first or found
    if found.same and (not best or found.distance<best.distance) then
     best=found
    end
    if found.digits==ctx.state.targeting_target then
     current=found
    end
   end
  end
 end
 local pick=best or first
 if current and current.same and best and current.distance<=best.distance+M.TARGETING_KEEP then
  pick=current
 end
 if pick then
  pick.others=fightable>1
  pick.targets=count
 end
 return pick,fightable
end

M.reader{name='targeting',order=20,read=function(ctx)
 ctx.targeting_opposing=nil
 ctx.targeting_macro=nil
 ctx.targeting_pick=nil
 ctx.targeting_count=0
 ctx.targeting_guard=false
 if not M.reading(ctx) then
  return
 end
 local ok,details=pcall(ctx.C.GetMissionIDDetails,ctx.mid)
 if ok and details~=nil and details.opposingFaction~=nil then
  local faction=ffi.string(details.opposingFaction)
  if faction~='' then
   ctx.targeting_opposing=faction
  end
 end
 local env=ctx.env
 if env.GetMissionObjectiveEncyclopediaReference then
  local step=(ctx.objective_step or 0)>0 and ctx.objective_step or 1
  local ok2,library,item=pcall(env.GetMissionObjectiveEncyclopediaReference,ctx.mission_lua,step)
  if ok2 and type(item)=='string' then
   if item:find('_macro$') then
    ctx.targeting_macro=item
   elseif not ctx.targeting_opposing and M.BOT_HUNT_FACTION_SET and M.BOT_HUNT_FACTION_SET[item] then
    ctx.targeting_opposing=item
   end
  end
 end
 if ctx.targeting_opposing then
  ctx.row_extra[#ctx.row_extra+1]='opp='..ctx.targeting_opposing
 end
 local fight=M.targeting_fight_objective(ctx)
 local guard=M.targeting_guard_objective(ctx)
 ctx.targeting_guard=guard
 if not fight then
  -- the latch is the fight's: a protect, fly-to or talk step after a fight starts without it
  ctx.state.targeting_engaged=nil
 end
 if ctx.kind=='object' and ctx.has_ship and (fight or guard) then
  local pick,count=M.targeting_pick(ctx,guard)
  ctx.targeting_pick=pick
  ctx.targeting_count=count
  if pick then
   ctx.row_extra[#ctx.row_extra+1]='pick='..pick.index..'/'..pick.targets..(pick.person and ':person' or '')..
    (guard and ':guard' or '')
  end
 end
end}

M.rule{name='targeting',order=250,
 when=function(ctx)
  local pick=ctx.targeting_pick
  if ctx.kind~='object' or pick==nil then
   return false
  end
  -- a protected object in the sector: every pick is the guard's, near or far (its line check; out of its reach the
  -- approach flies with the guns off), not only the readings its own when() takes before this rule
  if M.guard_owns and M.guard_owns(ctx) then
   return false
  end
  -- once it fights in this mission it keeps the fight to the last target (the built-ins would carry the close-in's
  -- state of the one before)
  local engaged=ctx.state.targeting_engaged==ctx.mission.id and M.targeting_fight_objective(ctx)
  return pick.targets>1 or pick.person or pick.group or engaged
 end,
 act=function(ctx)
  local pick=ctx.targeting_pick
  local label='target '..pick.digits..' '..pick.index..'/'..pick.targets..(pick.person and ' person' or '')
  return M.targeting_engage(ctx,pick,label)
 end}

-- A protect, defend, guard or escort step whose target near the ship is to be kept alive, while the mission's fight
-- words would make the built-in fight (400) shoot it: hold fire by it (a stopgap until a guard behaviour answers).
M.rule{name='targeting_hold',order=260,
 when=function(ctx)
  return ctx.kind=='object' and ctx.targeting_guard==true and ctx.targeting_pick==nil and ctx.fight==true and
   ctx.hostile~=true and ctx.near==true and M.BOT_FIGHT_CLASSES[ctx.class]==true
 end,
 act=function(ctx)
  ctx.settle()
  match_off(ctx)
  ctx.state.targeting_target=nil
  return 'target hold '..ctx.word(tostring(ctx.objective_type))..'='..ctx.target_id
 end}
