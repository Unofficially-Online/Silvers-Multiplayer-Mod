-- Subsystem fire and stand-off fire (rules of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog item
-- fight_subtargets). Three rules, all between undock (200) and approach (300): close to their targets they fly
-- themselves, because the approach rule's autopilot would fly into what they keep away from (a rigged asteroid's 1 km,
-- a lockbox the ship would ram) or onto a component nobody has seen X4's autopilot accept (a turret, an engine).
-- Farther than their takeover distance, or in another sector, they stand aside and the approach rule answers (except
-- 'subtarget', whose components the approach rule must not take: it flies to the component's ship itself).
-- Orders 246-248: after station_fight (240: a station's parts are its) and the guard (245: near a protected object its
-- line check comes first), before targeting (250), whose nearest-of-the-group fight would shoot a rigged field from
-- inside its blast, a lockbox's body or a ship whose parts the mission wants (the orders its own header asks for).
-- In the guard's situation (M.guard_owns of native_gate_bot_guard.lua: a protected object in the player's sector)
-- subtarget leaves a ship target and subtarget_standoff every target to the guard, also where the guard's own when()
-- does not answer: in the mocked probes of 24 Nov a part within M.SUBTARGET_FIRE_RANGE of a hull beyond the fight
-- range, and a big hull at which the stand-off's lead stopped the ship and fired from 3 km, were shot without its line
-- check. A part as the target (class '?') stays subtarget's: the guard aims at no parts.
--
--  subtarget          246  the objective's target is a subsystem (a turret, engine, shield generator, weapon or lock:
--                          GM_Destroy_Objects variant 4 points its objective at the L/XL ship's engines or turrets once
--                          the player is in the ship's sector; the tutorial's long-range scan target points it at a
--                          lockbox's locks), or the objective's target is a SHIP to fight whose objective text names
--                          its turrets, engines or shields (the components are read from the ship's upgrade slots:
--                          GetNumUpgradeSlots, GetUpgradeSlotCurrentComponent, as the stock menus read them; a station's
--                          turrets sit on its modules and are fight_station's, native_gate_bot_station.lua).
--                          Far: the autopilot to the component's ship (the moving L/XL trader). Near: the component
--                          becomes the soft target (SetSofttarget(component, ''), as the interact menu's "Target" on a
--                          surface element), the aim assist fires, and the ship is flown by one of M.SUBTARGET_WAYS:
--                          'close' (the fight's close-in by the throttle keys), 'match' (X4's match speed on the
--                          target: the moving trader's speed), 'standoff' (held at the component band's distance by the
--                          stop key). A lock is always held at the lockbox band (no close-in onto the box). The guns
--                          stop while the component's ship's hull is under M.SUBTARGET_PARENT_HULL_FLOOR: the mission
--                          wants the parts, a dead ship fails it (variant 4's AllowDestroy=false, -3).
--  subtarget_lockbox  247  a lockbox to open (objective 'unlock': GM_FindObject, GM_RetrieveItem's bail-out box):
--                          held still at M.SUBTARGET_BANDS.lockbox (an explosive box farther away), its locks the soft
--                          target one after another while they work. The box itself is never shot (a destroyed box
--                          fails the mission, -1, and fire at its body opens nothing). The locks are read with
--                          GetComponentData(box, 'locks') when X4's Lua answers it, else from this rule's own MD cue
--                          (native_gate_bot_subtarget.xml, cue SubtargetLocks: read only, it lists
--                          $box.locks.operational.list back to Lua by raise_lua_event). Until a list arrives the ship
--                          holds with the guns off (row: locks=unread ask / locks=unread hold). While the objective
--                          names a drop too (the collect reader's ctx.collect_choice from the objective), rule collect
--                          (290) takes the drop first: it is free to take, the box stays where it is.
--  subtarget_standoff 248  a rigged asteroid field or a big hull (ship_l, ship_xl) to destroy: held at the band's
--                          distance, fired at by the aim assist; too close, the decelerate key backs the ship off (X4's
--                          speed setpoint goes below zero). GM_Destroy_Objects variants 1-3 blow up EVERY member of the
--                          field that has any controllable within 1 km (ExplosionTicker, ExplosionRange 1km), so the
--                          rule reads every objective target (GetMissionIDObjectiveTarget 1..numTargets), aims at the
--                          nearest one and holds the band against it: no member is ever nearer than the nearest.
--
-- Flight: the autopilot leg of a stand-off ends early by the ship's own speed (GetComponentDetails speed, a read): when
-- the distance less the way the ship covers in M.SUBTARGET_LEAD_FACTOR readings is inside the band, not only once the
-- distance is (a reading is EVERY ticks apart, 2 s by default, and the ship still brakes after the stop).
-- Feedback: a way that leaves the objective's progress, its target count, the target and the target's hull where they
-- were for M.SUBTARGET_TRY_READINGS readings is followed by the next one (subtarget: the next of M.SUBTARGET_WAYS;
-- stand-off and lockbox: the next band of the target's kind, nearer). Each new aim (the next turret, the next asteroid,
-- the next box) starts again at the first way and the first band.
--
-- Calls (all a person's, captured): SetSofttarget (the target family), StartAutoPilot / StopAutoPilot (autopilot),
-- the throttle keys 13/14 and match speed (state 0x5b, replayed with the target family) by ctx.tap, the stop key
-- (action 0x7b, a replayed action) by gate.pilot_stock_inject, the aim assist's guns by ctx.guns, and the lock list's
-- cue by ctx.cheat (AddUITriggeredEvent, captured; the cue reads only, on every client in this player's scope).
-- Everything else is read only (GetSofttarget2 among them, to see whether another rule moved the soft target).
-- Per-mission state in ctx.state.subtarget_*; the rows name the target, the way and the flight
-- (MT_BOT ... action=subtarget_turret_<id>_of=<ship>_way=close_close_in_taps=1_fire).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* name; float hull; float shield; int speed; bool hasShield; } ComponentDetails;',
  'typedef struct { UniverseID softtargetID; const char* softtargetConnectionName; uint32_t messageID; } SofttargetDetails2;',
  'UniverseID GetTopLevelContainer(UniverseID componentid);',
  'bool IsSurfaceElement(const UniverseID componentid);',
  'bool IsComponentOperational(UniverseID componentid);',
  'size_t GetNumUpgradeSlots(UniverseID destructibleid, const char* macroname, const char* upgradetypename);',
  'UniverseID GetUpgradeSlotCurrentComponent(UniverseID destructibleid, const char* upgradetypename, size_t slot);',
  'ComponentDetails GetComponentDetails(const UniverseID componentid, const char*const connectionname);',
  'SofttargetDetails2 GetSofttarget2(void);'}) do
 pcall(ffi.cdef,line)
end

-- The component classes of a subsystem target (a target the bot's own class list names '?').
M.SUBTARGET_CLASSES={'turret','missileturret','engine','shieldgenerator','weapon','missilelauncher','lock'}
-- Words of the objective's text (lower case, the test profile's English) and the upgrade type they name.
M.SUBTARGET_TEXT_WORDS={{word='turret',kind='turret'},{word='engine',kind='engine'},{word='shield',kind='shield'}}
-- Objective types (GetActiveObjectiveType) under which a subsystem is shot. Under any other type X4 names (scan, hack,
-- repair, collect ...) nothing is shot; the mission's fight words count only while X4 names no type.
M.SUBTARGET_OBJECTIVES={destroy=true,attack=true,kill=true,unlock=true}
-- Mission type words of a lockbox to open when X4 names no objective type.
M.SUBTARGET_LOCKBOX_WORDS={find=true,retrieve=true,intelligence=true,destroy=true}
M.SUBTARGET_TAKEOVER=5000          -- metres: within this (one sector) the rules fly; farther, the approach rule
M.SUBTARGET_FIELD_TAKEOVER=50000   -- metres: a rigged field is flown by the stand-off from anywhere in its sector
M.SUBTARGET_FIELD_MAX=64           -- objective targets read at most (a rigged field's members)
M.SUBTARGET_BLAST=1000             -- metres: a rigged asteroid blows up with a controllable this near (ExplosionRange)
M.SUBTARGET_FIRE_RANGE=2500        -- metres from a component: near enough to target it and fire
M.SUBTARGET_PARENT_HULL_FLOOR=35   -- percent: the component's ship's hull under which the guns stop
M.SUBTARGET_BOX_HULL_FLOOR=60      -- percent: a lockbox's own hull under which the guns stop (lock fire hits it too)
M.SUBTARGET_TRY_READINGS=4         -- readings without a change before the next way
M.SUBTARGET_KEY_STOP=0x7b          -- the stop action: X4's speed setpoint to 0 (a replayed action)
M.SUBTARGET_KEY_MATCH=0x5b         -- the match speed state (replayed with the target family)
M.SUBTARGET_TICKS_PER_SECOND=30    -- the session's tick rate (TICK_RATE_ARMED hz=30)
M.SUBTARGET_READING_TICKS=60       -- ticks between two readings when the bot's own count cannot tell (EVERY's default)
M.SUBTARGET_LEAD_FACTOR=2          -- readings of flight the autopilot leg ends early by (the next reading and braking)
M.SUBTARGET_DRIFT=300              -- metres past the band a stopped ship may drift before the autopilot flies again
M.SUBTARGET_LOCK_ASK_AGAIN=5       -- readings before the lock list's cue is raised again (no answer, or no lock left)
M.SUBTARGET_LOCK_CONTROL='SubtargetLocks'   -- the cue's control (native_gate_bot_subtarget.xml)
M.SUBTARGET_WAYS={'close','match','standoff'}
-- Distance bands (metres) to hold, per kind of target, the first band first (the next one when it does not work).
M.SUBTARGET_BANDS={
 component={{min=700,max=1500}},
 lockbox={{min=250,max=700},{min=150,max=400}},
 lockbox_explosive={{min=1200,max=2200}},
 asteroid={{min=1300,max=2200},{min=1100,max=1500}},   -- the script's blast reaches 1 km (M.SUBTARGET_BLAST)
 big_hull={{min=1200,max=2200},{min=700,max=1200}},
}

-- A C function of X4's (a read), nil when it is missing or raises.
local function read_c(ctx,name,...)
 local ok,value=pcall(function(...)
  return ctx.C[name](...)
 end,...)
 if ok then
  return value
 end
 return nil
end

-- A component's GetComponentData field, nil when it cannot be read.
local function read_data(ctx,lua_id,field)
 local ok,value=pcall(ctx.env.GetComponentData,lua_id,field)
 if ok then
  return value
 end
 return nil
end

local function is_class(ctx,id,class)
 return read_c(ctx,'IsComponentClass',id,class)==true
end

local function nonzero(id)
 return id~=nil and tonumber(id)~=nil and tonumber(id)~=0
end

-- A number read as a percentage, nil for anything else.
local function hull_of(ctx,lua_id)
 local hull=read_data(ctx,lua_id,'hullpercent')
 if type(hull)=='number' then
  return hull
 end
 return nil
end

-- The class of a subsystem target ('turret', 'engine' ... or 'surface' for another surface element), nil for none.
function M.subtarget_component_class(ctx,id)
 for _,class in ipairs(M.SUBTARGET_CLASSES) do
  if is_class(ctx,id,class) then
   return class
  end
 end
 if read_c(ctx,'IsSurfaceElement',id)==true then
  return 'surface'
 end
 return nil
end

-- The ship or station a component belongs to (UniverseID), nil for none.
function M.subtarget_parent(ctx,id)
 local parent=read_c(ctx,'GetTopLevelContainer',id)
 if nonzero(parent) and tonumber(parent)~=tonumber(id) then
  return parent
 end
 return nil
end

-- The upgrade type the objective's text names (turret, engine, shield), nil for none.
function M.subtarget_named_kind(ctx)
 local text=(tostring(ctx.text or '')..' '..tostring(ctx.objective_action_text or '')):lower()
 for _,entry in ipairs(M.SUBTARGET_TEXT_WORDS) do
  if text:find(entry.word,1,true) then
   return entry.kind
  end
 end
 return nil
end

-- Whether a component still works (a component X4 cannot answer for counts as working).
local function operational(ctx,id)
 return read_c(ctx,'IsComponentOperational',id)~=false
end

-- The first working component of an upgrade type on a ship, as the stock menus list its slots (1..n).
function M.subtarget_slot_component(ctx,holder,kind)
 local count=tonumber(read_c(ctx,'GetNumUpgradeSlots',holder,'',kind)) or 0
 for slot=1,count do
  local component=read_c(ctx,'GetUpgradeSlotCurrentComponent',holder,kind,slot)
  if nonzero(component) and operational(ctx,component) then
   return component
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The lock list from this rule's MD cue (native_gate_bot_subtarget.xml). The cue raises LocksBegin (the box), one Lock
-- per working lock, then LocksEnd (the count, -1 when the box could not be read). The events reach every client's Lua
-- (the cue runs on every client in the player's scope); they only fill this table, which only a bot reads.

M.subtarget_lock_answers={}        -- box digits -> {locks={<Lua IDs>}, done=<bool>, valid=<bool>}
local lock_answer_box=nil          -- the box whose answer is arriving

-- The decimal digits of a Lua ID that X4 hands to an event, nil when it cannot be converted.
local function event_digits(object)
 local convert=ConvertIDTo64Bit
 if type(convert)~='function' then
  return nil
 end
 local ok,value=pcall(convert,object)
 if not ok or value==nil then
  return nil
 end
 return tostring(value):match('(%d+)')
end

function M.subtarget_on_locks_begin(_,box)
 local digits=event_digits(box)
 lock_answer_box=digits
 if digits then
  M.subtarget_lock_answers[digits]={locks={},done=false,valid=false}
 end
end

function M.subtarget_on_lock(_,lock)
 local answer=lock_answer_box and M.subtarget_lock_answers[lock_answer_box]
 if answer then
  answer.locks[#answer.locks+1]=lock
 end
end

function M.subtarget_on_locks_end(_,count)
 local answer=lock_answer_box and M.subtarget_lock_answers[lock_answer_box]
 if answer then
  answer.done=true
  answer.valid=(tonumber(count) or -1)>=0
 end
 lock_answer_box=nil
end

if type(RegisterEvent)=='function' then
 RegisterEvent('X4LAN_BotSubtarget.LocksBegin',M.subtarget_on_locks_begin)
 RegisterEvent('X4LAN_BotSubtarget.Lock',M.subtarget_on_lock)
 RegisterEvent('X4LAN_BotSubtarget.LocksEnd',M.subtarget_on_locks_end)
end

-- The raw lock list of a box: GetComponentData's 'locks' when X4's Lua answers it, else the MD cue's answer; nil (and
-- no source) when neither has one.
local function raw_locks(ctx,box_lua,box_digits)
 local data=read_data(ctx,box_lua,'locks')
 if type(data)=='table' then
  return data,'data'
 end
 local answer=M.subtarget_lock_answers[box_digits]
 if answer and answer.done and answer.valid then
  return answer.locks,'md'
 end
 return nil,nil
end

-- A lockbox's working locks ({id, digits}), nil when no list could be read; the list's source ('data' or 'md').
function M.subtarget_locks(ctx,box_lua,box_digits)
 local locks,source=raw_locks(ctx,box_lua,box_digits)
 if locks==nil then
  return nil,nil
 end
 local working={}
 for _,lock in ipairs(locks) do
  local ok,converted=pcall(ctx.env.ConvertIDTo64Bit,lock)
  local digits=ok and ctx.plain(converted) or '0'
  if digits~='0' then
   local id=ctx.u64(digits)
   if operational(ctx,id) then
    working[#working+1]={id=id,digits=digits}
   end
  end
 end
 return working,source
end

-- The lock list's cue for the target box, at most once in M.SUBTARGET_LOCK_ASK_AGAIN readings; true when raised.
local function ask_locks(ctx)
 local state=ctx.state
 local asked=state.subtarget_lock_asked[ctx.target_id]
 if asked~=nil and ctx.readings-asked<M.SUBTARGET_LOCK_ASK_AGAIN then
  return false
 end
 state.subtarget_lock_asked[ctx.target_id]=ctx.readings
 ctx.cheat(M.SUBTARGET_LOCK_CONTROL,{box=ctx.target_lua})
 return true
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Shared state and flight.

-- The rules' state for this reading: everything again on a new mission; the way, the band and the stop again for a new
-- aim (the next turret, asteroid or box); the soft target is no longer trusted when another rule answered in between.
local function fresh(ctx,aim_digits)
 local state=ctx.state
 if state.subtarget_mission~=ctx.mission.id then
  state.subtarget_mission=ctx.mission.id
  state.subtarget_target=nil
  state.subtarget_flying=nil
  state.subtarget_aim_digits=nil
  state.subtarget_lock_asked={}
 end
 if state.subtarget_answered~=ctx.readings-1 then
  state.subtarget_target=nil
 end
 state.subtarget_answered=ctx.readings
 if state.subtarget_aim_digits~=aim_digits then
  state.subtarget_aim_digits=aim_digits
  state.subtarget_key=nil
  state.subtarget_still=0
  state.subtarget_way=1
  state.subtarget_band=1
  state.subtarget_stopped=false
  state.subtarget_matched=nil
 end
end

-- The soft target's digits as X4 has it now (the stock menus' GetSofttarget2), nil when it cannot be read.
local function current_softtarget(ctx)
 local details=read_c(ctx,'GetSofttarget2')
 if details==nil then
  return nil
 end
 return ctx.plain(details.softtargetID)
end

-- The soft target (the interact menu's "Target"), set again whenever it is not the aim: X4's own soft target when it
-- can be read, else this rule's last one. The fight rule's own target is let go so that it targets again when it
-- answers.
local function aim_at(ctx,id,digits)
 local state=ctx.state
 local current=current_softtarget(ctx)
 local due
 if current~=nil then
  due=current~=digits
 else
  due=state.subtarget_target~=digits
 end
 state.subtarget_target=digits
 if due then
  state.target=nil
  ctx.C.SetSofttarget(id,'')
 end
end

-- Feedback: true when the key (progress, target count, target, hull) has stood still for M.SUBTARGET_TRY_READINGS
-- readings; the count starts again then.
local function stalled(ctx,key)
 local state=ctx.state
 if state.subtarget_key~=key then
  state.subtarget_key=key
  state.subtarget_still=0
  return false
 end
 state.subtarget_still=state.subtarget_still+1
 if state.subtarget_still>=M.SUBTARGET_TRY_READINGS then
  state.subtarget_still=0
  return true
 end
 return false
end

local function stop_autopilot(ctx)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  ctx.state.follow=nil
 end
end

-- The autopilot to an object, asked again only when it stopped or flies elsewhere.
local function fly_to(ctx,object_lua,digits)
 local state=ctx.state
 state.subtarget_stopped=false
 if not ctx.C.IsAutoPilotActive() or state.subtarget_flying~=digits then
  state.subtarget_flying=digits
  state.follow=nil
  ctx.env.StartAutoPilot(object_lua)
 end
end

-- The player's ship's speed (m/s): the motion reader's when it has one, else GetComponentDetails (a read); nil unread.
local function own_speed(ctx)
 if type(ctx.motion)=='table' and type(ctx.motion.speed)=='number' then
  return ctx.motion.speed
 end
 local details=read_c(ctx,'GetComponentDetails',ctx.ship,'')
 if details==nil then
  return nil
 end
 return tonumber(details.speed)
end

-- Metres the ship covers in M.SUBTARGET_LEAD_FACTOR readings at its speed (0 when the speed is unread). The bot reads
-- at every EVERY-th tick from its first, so its tick over its reading count is EVERY.
function M.subtarget_lead(ctx)
 local speed=own_speed(ctx)
 if not speed or speed<=0 then
  return 0
 end
 local readings=math.max(1,tonumber(ctx.readings) or 1)
 local reading_ticks=(tonumber(ctx.tick) or 0)/readings
 if reading_ticks<=0 then
  reading_ticks=M.SUBTARGET_READING_TICKS
 end
 local reading_seconds=reading_ticks/M.SUBTARGET_TICKS_PER_SECOND
 return speed*reading_seconds*M.SUBTARGET_LEAD_FACTOR
end

-- Holding a distance band from a target: the autopilot to it while the distance less the ship's lead is farther than
-- the band (a stopped ship may drift M.SUBTARGET_DRIFT past it first), then the stop key once (the ship stands), and
-- the decelerate key while nearer than the band (backwards). Returns the flight's words, 'standoff approach ...' while
-- the ship is still on its way.
function M.subtarget_hold(ctx,band,object_lua,digits,distance)
 local state=ctx.state
 local lead=M.subtarget_lead(ctx)
 local reach=band.max
 if state.subtarget_stopped then
  reach=band.max+M.SUBTARGET_DRIFT
 end
 if distance-lead>reach then
  fly_to(ctx,object_lua,digits)
  return 'standoff approach '..math.floor(distance)
 end
 state.subtarget_flying=nil
 stop_autopilot(ctx)
 if distance<band.min then
  ctx.tap(M.BOT_KEY_DECELERATE)
  state.subtarget_stopped=false
  return 'standoff back '..math.floor(distance)
 end
 if not state.subtarget_stopped then
  state.subtarget_stopped=true
  state.taps=0      -- the close-in's count of accelerate taps: the stop key sets the speed to 0
  ctx.tools.gate.pilot_stock_inject('action',M.SUBTARGET_KEY_STOP,0)
  local words='standoff stop '..math.floor(distance)
  if lead>0 then
   words=words..' lead='..math.floor(lead)
  end
  return words
 end
 return 'standoff hold '..math.floor(distance)
end

local function approaching(moved)
 return moved:find('^standoff approach')~=nil
end

-- Whether the objective asks for something to be shot: the objective's type when X4 names one, else the mission's
-- fight (its type words or the target's hostility).
local function shooting(ctx)
 local objective=ctx.objective_type or ''
 if objective~='' then
  return M.SUBTARGET_OBJECTIVES[objective]==true
 end
 return ctx.fight==true
end

local function close_by(ctx)
 return ctx.same_sector and ctx.distance>=0 and ctx.distance<=M.SUBTARGET_TAKEOVER
end

-- ---------------------------------------------------------------------------------------------------------------------
-- subtarget: a turret, engine, shield or lock of the objective's target.

-- The subsystem to shoot this reading: {component, digits, class, parent}, or nil.
local function find_aim(ctx)
 if ctx.class=='?' then
  local class=M.subtarget_component_class(ctx,ctx.target)
  if class then
   return {component=ctx.target,digits=ctx.target_id,class=class,parent=M.subtarget_parent(ctx,ctx.target)}
  end
  return nil
 end
 if not (ctx.class=='ship' and close_by(ctx)) then
  return nil
 end
 local kind=M.subtarget_named_kind(ctx)
 if not kind then
  return nil
 end
 local component=M.subtarget_slot_component(ctx,ctx.target,kind)
 if not component then
  return nil
 end
 return {component=component,digits=ctx.plain(component),class=kind,parent=ctx.target}
end

-- The component's distance and whether it is in the player's sector (its ship's sector when its own is not read).
local function where(ctx,aim)
 if ctx.class=='?' and ctx.lookup_ok then
  return ctx.distance,ctx.same_sector
 end
 local holder=aim.parent or aim.component
 local sector=read_data(ctx,ctx.lua_id(holder),'sector')
 local same=sector~=nil and tostring(sector)==tostring(ctx.own_sector)
 if not same then
  return -1,false
 end
 local distance=tonumber(read_c(ctx,'GetDistanceBetween',ctx.ship,aim.component)) or -1
 return distance,distance>=0
end

-- The flight of the current way, near a component.
local function fly_way(ctx,way,fly_lua,fly_digits,distance)
 local state=ctx.state
 if way=='close' then
  return ctx.close_in(fly_lua,distance)
 end
 if way=='match' then
  stop_autopilot(ctx)
  if state.subtarget_matched~=fly_digits then
   state.subtarget_matched=fly_digits
   ctx.tap(M.SUBTARGET_KEY_MATCH)
   return 'match_speed'
  end
  return 'matched'
 end
 local band=M.SUBTARGET_BANDS.component[1]
 return M.subtarget_hold(ctx,band,fly_lua,fly_digits,distance)
end

-- A lock as the objective's target: held at the lockbox band from the lock itself (never closed in onto the box).
local function lock_fire(ctx,aim,words,distance)
 local band=M.SUBTARGET_BANDS.lockbox[1]
 local moved=M.subtarget_hold(ctx,band,ctx.lua_id(aim.component),aim.digits,distance)
 if approaching(moved) then
  ctx.guns(false)
  return words..' '..moved
 end
 aim_at(ctx,aim.component,aim.digits)
 ctx.guns(true)
 return words..' way=standoff '..moved..' fire'
end

M.rule{name='subtarget',order=246,
 when=function(ctx)
  if ctx.kind~='object' or not shooting(ctx) then
   return false
  end
  -- a ship in the guard's situation (a protected object in the sector) is the guard's: its line check (a part as the
  -- target stays this rule's; the guard aims at no parts)
  if ctx.class~='?' and M.guard_owns and M.guard_owns(ctx) then
   return false
  end
  ctx.state.subtarget_aim=find_aim(ctx)
  return ctx.state.subtarget_aim~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local aim=state.subtarget_aim
  fresh(ctx,aim.digits)
  local fly_id=aim.parent or aim.component
  local fly_digits=ctx.plain(fly_id)
  local fly_lua=ctx.lua_id(fly_id)
  local words='subtarget '..aim.class..' '..aim.digits..' of='..(aim.parent and fly_digits or '-')
  local distance,same=where(ctx,aim)
  if not same then
   ctx.guns(false)
   fly_to(ctx,fly_lua,fly_digits)
   return words..' approach other_sector'
  end
  local parent_hull=aim.parent and hull_of(ctx,fly_lua) or nil
  if parent_hull and parent_hull<M.SUBTARGET_PARENT_HULL_FLOOR then
   ctx.guns(false)
   return words..' hold_fire parent_hull='..math.floor(parent_hull)
  end
  if aim.class=='lock' then
   return lock_fire(ctx,aim,words,distance)
  end
  if distance>M.SUBTARGET_FIRE_RANGE then
   ctx.guns(false)
   fly_to(ctx,fly_lua,fly_digits)
   return words..' approach '..math.floor(distance)
  end
  state.subtarget_flying=nil
  aim_at(ctx,aim.component,aim.digits)
  local own_hull=hull_of(ctx,ctx.lua_id(aim.component))
  local key=ctx.progress..'|'..tostring(ctx.num_targets)..'|'..aim.digits..'|'..tostring(own_hull and math.floor(own_hull))
  if stalled(ctx,key) then
   state.subtarget_way=state.subtarget_way%#M.SUBTARGET_WAYS+1
   state.subtarget_stopped=false
  end
  local way=M.SUBTARGET_WAYS[state.subtarget_way]
  local moved=fly_way(ctx,way,fly_lua,fly_digits,distance)
  ctx.guns(true)
  return words..' way='..way..' '..moved..' fire'
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- subtarget_lockbox: a lockbox to open, by its locks.

M.rule{name='subtarget_lockbox',order=247,
 when=function(ctx)
  if ctx.kind~='object' or ctx.class~='lockbox' or not close_by(ctx) then
   return false
  end
  local drop=ctx.collect_choice
  if drop~=nil and drop.source=='objective' then
   return false          -- the objective's drop first (rule collect)
  end
  local objective=ctx.objective_type or ''
  if objective=='unlock' then
   return true
  end
  return objective=='' and (ctx.fight or ctx.any(ctx.words,M.SUBTARGET_LOCKBOX_WORDS))
 end,
 act=function(ctx)
  fresh(ctx,ctx.target_id)
  local state=ctx.state
  local macro=tostring(read_data(ctx,ctx.target_lua,'macro') or '')
  local explosive=macro:find('explosive',1,true)~=nil
  local bands=explosive and M.SUBTARGET_BANDS.lockbox_explosive or M.SUBTARGET_BANDS.lockbox
  local band=bands[(state.subtarget_band-1)%#bands+1]
  local words='subtarget lockbox '..ctx.target_id..(explosive and ' explosive' or '')
  local moved=M.subtarget_hold(ctx,band,ctx.target_lua,ctx.target_id,ctx.distance)
  if approaching(moved) then
   ctx.guns(false)
   return words..' '..moved
  end
  local box_hull=hull_of(ctx,ctx.target_lua)
  if box_hull and box_hull<M.SUBTARGET_BOX_HULL_FLOOR then
   ctx.guns(false)
   return words..' hold_fire box_hull='..math.floor(box_hull)
  end
  local locks,source=M.subtarget_locks(ctx,ctx.target_lua,ctx.target_id)
  if locks==nil or #locks==0 then
   -- no list yet, or no working lock left: the box is never shot; the list is asked for (again)
   ctx.guns(false)
   local asked=ask_locks(ctx)
   local count=locks and '0' or 'unread'
   return words..' locks='..count..' '..(asked and 'ask' or 'hold')..' '..moved
  end
  local key=ctx.progress..'|'..ctx.target_id..'|'..#locks..'|'..tostring(box_hull and math.floor(box_hull))
  if stalled(ctx,key) then
   state.subtarget_band=state.subtarget_band+1
   state.subtarget_stopped=false
  end
  local lock=locks[1]
  aim_at(ctx,lock.id,lock.digits)
  ctx.guns(true)
  return words..' lock='..lock.digits..' locks='..#locks..' from='..source..' '..moved..' fire'
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- subtarget_standoff: a rigged asteroid field or a big hull, from a distance.

-- The objective's targets in the player's sector ({id, digits, lua, distance}), nearest first.
function M.subtarget_field(ctx)
 local members={}
 local count=math.min(tonumber(ctx.num_targets) or 0,M.SUBTARGET_FIELD_MAX)
 for index=1,count do
  local member=read_c(ctx,'GetMissionIDObjectiveTarget',ctx.mid,index)
  if nonzero(member) then
   local member_lua=ctx.lua_id(member)
   local sector=read_data(ctx,member_lua,'sector')
   local distance=tonumber(read_c(ctx,'GetDistanceBetween',ctx.ship,member))
   local here=sector~=nil and tostring(sector)==tostring(ctx.own_sector)
   if here and distance and distance>=0 then
    members[#members+1]={id=member,digits=ctx.plain(member),lua=member_lua,distance=distance}
   end
  end
 end
 table.sort(members,function(first,second)
  if first.distance~=second.distance then
   return first.distance<second.distance
  end
  return first.digits<second.digits
 end)
 return members
end

-- The kind of stand-off target ('asteroid', 'big_hull'), nil for none. A big hull whose objective names its turrets,
-- engines or shields is no stand-off target: the mission wants those parts and its hull alive (rule subtarget).
local function standoff_kind(ctx)
 if ctx.class=='asteroid' then
  return 'asteroid'
 end
 if ctx.class~='ship' or M.subtarget_named_kind(ctx) then
  return nil
 end
 if is_class(ctx,ctx.target,'ship_l') or is_class(ctx,ctx.target,'ship_xl') then
  return 'big_hull'
 end
 return nil
end

-- The stand-off's aim this reading ({id, digits, lua, distance, field}), nil when the rule does not answer: the nearest
-- member of a rigged field anywhere in the sector, a big hull within M.SUBTARGET_TAKEOVER.
local function standoff_aim(ctx,kind)
 if kind=='asteroid' then
  local field=M.subtarget_field(ctx)
  local nearest=field[1]
  if nearest==nil or nearest.distance>M.SUBTARGET_FIELD_TAKEOVER then
   return nil
  end
  nearest.field=#field
  return nearest
 end
 if not close_by(ctx) then
  return nil
 end
 return {id=ctx.target,digits=ctx.target_id,lua=ctx.target_lua,distance=ctx.distance}
end

M.rule{name='subtarget_standoff',order=248,
 when=function(ctx)
  -- shot under a shooting objective, not under 'unlock' (a box's locks are subtarget_lockbox's)
  if ctx.kind~='object' or not shooting(ctx) or ctx.objective_type=='unlock' then
   return false
  end
  -- the guard's situation (a protected object in the sector): its line check, also beyond its fight range, where the
  -- stand-off's lead would stop and fire
  if M.guard_owns and M.guard_owns(ctx) then
   return false
  end
  local kind=standoff_kind(ctx)
  if kind==nil then
   return false
  end
  ctx.state.subtarget_kind=kind
  ctx.state.subtarget_standoff_aim=standoff_aim(ctx,kind)
  return ctx.state.subtarget_standoff_aim~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local kind=state.subtarget_kind
  local aim=state.subtarget_standoff_aim
  fresh(ctx,aim.digits)
  local bands=M.SUBTARGET_BANDS[kind]
  local band=bands[(state.subtarget_band-1)%#bands+1]
  local words='subtarget '..kind..' '..aim.digits
  if aim.field then
   words=words..' field='..aim.field
  end
  words=words..' band='..band.min..'-'..band.max
  -- the nearest member is held: no other member of the field is nearer, so none comes inside the band's minimum
  local moved=M.subtarget_hold(ctx,band,aim.lua,aim.digits,aim.distance)
  if approaching(moved) then
   ctx.guns(false)
   return words..' '..moved
  end
  aim_at(ctx,aim.id,aim.digits)
  local hull=hull_of(ctx,aim.lua)
  local key=ctx.progress..'|'..aim.digits..'|'..tostring(hull and math.floor(hull))
  if stalled(ctx,key) then
   state.subtarget_band=state.subtarget_band+1
   state.subtarget_stopped=false
  end
  ctx.guns(true)
  return words..' '..moved..' fire'
 end}
