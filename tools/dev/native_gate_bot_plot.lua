-- Plot steps of the mission bot (tools/dev/native_gate_mission_bot.lua): what the per-plot rule files
-- (tools/dev/native_gate_bot_plot_<name>.lua, one file per plot) share. This file holds no rule of its own:
--   reader plot (order 20)  what the objective's target object is for a plot: a ring of the time trial
--                           (rml_race_timetrial.xml), the finish line of the Fan's race (story_thefan.xml Ch7) or an
--                           anomaly (class anomaly, wormhole_* macros). ctx.plot_macro, ctx.plot_ring,
--                           ctx.plot_finish, ctx.plot_anomaly; the row word plotobj=ring|finish|anomaly.
--   M.plot_text(ctx, page, line)        the game's own text (ReadText), nil when it has none
--   M.plot_mission_is(ctx, page, line)  the mission's name is that text (a plot's own mission names)
--   M.plot_action_is(ctx, page, line)   the active objective's action text is (or the objective's text holds) it
--   M.plot_current(ctx)                 the objective's target as a fly-through target
--   M.plot_object(ctx, id)              any object as a fly-through target (its sector and distance read)
--   M.plot_offset(ctx, id)              an object in the ship's frame: x right, y up, z ahead (metres)
--   M.plot_brake(ctx)                   the autopilot ends and the stop key (Backspace) is pressed
--   M.plot_fly_through(ctx, label[, target])  fly the ship THROUGH the object, as a person does (below)
-- Every world-changing call here is one the bot already makes and the UI replay captures: StartAutoPilot and
-- StopAutoPilot (the autopilot family) and the flight keys of the player's own record (gate.pilot_stock_inject:
-- the throttle states 13/14, the strafe states 6..9 and the stop action 0x7b, all in the stock replay set,
-- players/input/pilot_stock.h pstk_replay_states / pstk_replay_actions). Everything else is read only.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'UIPosRot GetPositionalOffset(UniverseID positionalid, UniverseID spaceid);'}) do
 pcall(ffi.cdef,line)
end
if not pcall(ffi.typeof,'UIPosRot') then
 pcall(ffi.cdef,'typedef struct {float x,y,z,yaw,pitch,roll;} UIPosRot;')
 pcall(ffi.cdef,'UIPosRot GetPositionalOffset(UniverseID positionalid, UniverseID spaceid);')
end

M.PLOT_RING_MACRO='triggerobject_race_checkpoint_01_macro'    -- a ring of the time trial (its TrackObjects)
M.PLOT_FINISH_MACRO='triggerobject_race_finish_01_macro'      -- the finish line of the Fan's race ($FinishLine)
M.PLOT_ANOMALY_PREFIX='wormhole_'                             -- wormhole_v1_macro, wormhole_v1_standalone_macro

-- The fly-through (M.plot_fly_through). Metres, degrees, taps, readings.
M.PLOT_THROUGH_RANGE=2500       -- nearer than this the flight keys take the ship through (the autopilot ends first)
M.PLOT_THROUGH_TURN=1500        -- farther than this a target off the nose line is turned to by the autopilot again
M.PLOT_THROUGH_LATERAL=60       -- beside the ship's nose line by more than this: a strafe tap lines the target up
M.PLOT_THROUGH_OFF_LINE=300     -- beside the nose line by more than this: too far to strafe, the ship turns instead
M.PLOT_THROUGH_TAPS=6           -- accelerate taps at most after the autopilot ended
M.PLOT_THROUGH_MISSES=3         -- passes beside the target (it went behind the ship) before the autopilot way
M.PLOT_THROUGH_STALLS=3         -- readings of the autopilot way with the autopilot ended near it before the keys again
M.PLOT_THROUGH_WAY_READINGS=20  -- readings of the autopilot way at most before the keys again

-- The player's flight keys (the stock input states and actions the replay carries in the player's own record).
M.PLOT_KEY_STRAFE_LEFT=6
M.PLOT_KEY_STRAFE_RIGHT=7
M.PLOT_KEY_STRAFE_UP=8
M.PLOT_KEY_STRAFE_DOWN=9
M.PLOT_ACTION_STOP=0x7b         -- INPUT_ACTION_STOP (Backspace): the occupied ship's engine target to zero

M.PLOT_WAY_KEYS='keys'
M.PLOT_WAY_AUTOPILOT='autopilot'

-- ---------------------------------------------------------------------------------------------------------------------
-- Texts and names.

-- The game's text of {page, line}, nil when the game has none (X4 answers a missing text with its own reference).
function M.plot_text(ctx,page,line)
 local env=ctx.env
 if not env or not env.ReadText then
  return nil
 end
 local ok,text=pcall(env.ReadText,page,line)
 if not ok or type(text)~='string' or text=='' then
  return nil
 end
 if text:find('^ReadText') then
  return nil
 end
 return text
end

-- The mission's name is the plot's own text {page, line} (every chapter's mission carries its plot's name).
function M.plot_mission_is(ctx,page,line)
 local name=M.plot_text(ctx,page,line)
 return name~=nil and ctx.mission~=nil and ctx.mission.name==name
end

-- The active objective step asks for the action {page, line} (a custom objective's customaction): the step's action
-- text is it, or the objective's text holds it.
function M.plot_action_is(ctx,page,line)
 local wanted=M.plot_text(ctx,page,line)
 if not wanted then
  return false
 end
 if ctx.objective_action_text==wanted then
  return true
 end
 return (ctx.text or ''):find(wanted,1,true)~=nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The reader.

local function plot_object_word(ctx)
 if ctx.plot_ring then
  return 'ring'
 end
 if ctx.plot_finish then
  return 'finish'
 end
 if ctx.plot_anomaly then
  return 'anomaly'
 end
 return nil
end

M.reader{name='plot',order=20,read=function(ctx)
 ctx.plot_macro=''
 ctx.plot_ring=false
 ctx.plot_finish=false
 ctx.plot_anomaly=false
 if ctx.kind~='object' or not M.reading(ctx) then
  return
 end
 local ok,macro=pcall(ctx.env.GetComponentData,ctx.target_lua,'macro')
 if ok and type(macro)=='string' then
  ctx.plot_macro=macro
 end
 ctx.plot_ring=ctx.plot_macro==M.PLOT_RING_MACRO
 ctx.plot_finish=ctx.plot_macro==M.PLOT_FINISH_MACRO
 local class_ok,is_anomaly=pcall(ctx.C.IsComponentClass,ctx.target,'anomaly')
 local by_class=class_ok and is_anomaly==true
 local by_macro=ctx.plot_macro:sub(1,#M.PLOT_ANOMALY_PREFIX)==M.PLOT_ANOMALY_PREFIX
 ctx.plot_anomaly=by_class or by_macro
 local word=plot_object_word(ctx)
 if word then
  ctx.row_extra[#ctx.row_extra+1]='plotobj='..word
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- Targets, places and keys.

-- The objective's target as a fly-through target (what the bot read of it this reading).
function M.plot_current(ctx)
 return {id=ctx.target,lua=ctx.target_lua,digits=ctx.target_id,same_sector=ctx.same_sector==true,
  distance=ctx.distance or -1}
end

-- Any object as a fly-through target: its sector against the ship's, the distance in that sector (-1 elsewhere).
function M.plot_object(ctx,id)
 local digits=ctx.plain(id)
 local target={id=ctx.u64(digits),lua=ctx.lua_id(digits),digits=digits,same_sector=false,distance=-1}
 local ok,target_sector=pcall(ctx.env.GetComponentData,target.lua,'sectorid')
 local ok2,own_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if ok and ok2 and target_sector~=nil and tostring(target_sector)==tostring(own_sector) then
  target.same_sector=true
  target.distance=ctx.C.GetDistanceBetween(ctx.ship,target.id)
 end
 return target
end

-- The object in the frame of the player's ship (x right, y up, z ahead, metres), nil when X4 cannot say.
function M.plot_offset(ctx,id)
 local ok,offset=pcall(ctx.C.GetPositionalOffset,id,ctx.ship)
 if not ok or offset==nil then
  return nil
 end
 return {x=tonumber(offset.x) or 0,y=tonumber(offset.y) or 0,z=tonumber(offset.z) or 0}
end

-- How far the object is beside the ship's nose line (metres): the distance it would pass by flying straight on.
function M.plot_beside(offset)
 return math.sqrt(offset.x*offset.x+offset.y*offset.y)
end

-- The stop key, as a person presses Backspace: the engine target goes to zero and the ship comes to rest.
function M.plot_stop_key(ctx)
 ctx.tools.gate.pilot_stock_inject('action',M.PLOT_ACTION_STOP,0)
end

-- The autopilot ends (when it runs) and the stop key: the ship holds still.
function M.plot_brake(ctx)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 M.plot_stop_key(ctx)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The fly-through: the ship flies through the target object (a race ring, a finish line, an anomaly) as a person flies
-- it. Far (beyond M.PLOT_THROUGH_RANGE, or in another sector) X4's autopilot takes it there (it also turns the ship
-- towards it). Near, the autopilot ends and the flight keys take the ship through: a target ahead and less than
-- M.PLOT_THROUGH_LATERAL beside the nose line gets accelerate taps (at most M.PLOT_THROUGH_TAPS), one farther beside
-- it a strafe tap towards it; a target behind the ship or too far off the line (M.PLOT_THROUGH_OFF_LINE) is turned to
-- by the autopilot once the ship is M.PLOT_THROUGH_TURN away (the autopilot stops short of what is nearer; once
-- turning it goes on until the target is on the line or it ends), and until then the ship flies on, clear of it.
-- Feedback: M.PLOT_THROUGH_MISSES passes beside the target (it went from ahead to
-- behind and the objective did not move on) bring the other way, X4's autopilot all the way in; that way gives back
-- to the keys once the autopilot has stood near the target for M.PLOT_THROUGH_STALLS readings or after
-- M.PLOT_THROUGH_WAY_READINGS readings. A new target (the next ring, the other anomaly) starts afresh.

local function through_state(ctx,digits)
 local state=ctx.state.plot_through
 if state==nil or state.target~=digits then
  state={target=digits,way=M.PLOT_WAY_KEYS,taps=0,misses=0,ahead=false,stalls=0,way_readings=0,
   autopilot=false}
  ctx.state.plot_through=state
 end
 return state
end

-- The autopilot to the target, unless it already flies there; true when it was started now.
local function autopilot_to(ctx,state,target)
 if ctx.C.IsAutoPilotActive() and state.autopilot then
  return false
 end
 ctx.env.StartAutoPilot(target.lua)
 state.autopilot=true
 state.taps=0          -- the autopilot sets its own speed
 return true
end

local function autopilot_off(ctx,state)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 state.autopilot=false
end

-- One accelerate tap while taps are left (the speed set point rises with each and stays).
local function push(ctx,state)
 if state.taps>=M.PLOT_THROUGH_TAPS then
  return 'coast taps='..state.taps
 end
 ctx.tap(M.BOT_KEY_ACCELERATE)
 state.taps=state.taps+1
 return 'push taps='..state.taps
end

-- One strafe tap towards the target, on the axis it is farther off.
local function strafe(ctx,offset)
 local key
 if math.abs(offset.x)>=math.abs(offset.y) then
  key=offset.x>0 and M.PLOT_KEY_STRAFE_RIGHT or M.PLOT_KEY_STRAFE_LEFT
 else
  key=offset.y>0 and M.PLOT_KEY_STRAFE_UP or M.PLOT_KEY_STRAFE_DOWN
 end
 ctx.tap(key)
 return 'line_up key='..key..' beside='..math.floor(M.plot_beside(offset))
end

-- The ship went past the target without the objective moving on: counted; enough of them bring the autopilot way.
local function count_miss(ctx,state,offset)
 local passed=state.ahead and offset.z<0
 state.ahead=offset.z>0
 if not passed then
  return false
 end
 state.misses=state.misses+1
 if state.misses<M.PLOT_THROUGH_MISSES then
  return false
 end
 state.way=M.PLOT_WAY_AUTOPILOT
 state.way_readings=0
 state.stalls=0
 state.misses=0
 state.ahead=false
 return true
end

local function keys_way(ctx,state,target,offset)
 if count_miss(ctx,state,offset) then
  autopilot_to(ctx,state,target)
  return 'missed next_way='..M.PLOT_WAY_AUTOPILOT
 end
 local beside=M.plot_beside(offset)
 local on_line=offset.z>0 and beside<=M.PLOT_THROUGH_OFF_LINE
 if not on_line then
  -- the autopilot is turning the ship to it: it goes on until the target is on the line or the autopilot ends
  if state.autopilot and ctx.C.IsAutoPilotActive() then
   return 'turning misses='..state.misses
  end
  if target.distance>M.PLOT_THROUGH_TURN then
   autopilot_to(ctx,state,target)
   return 'turn misses='..state.misses
  end
  autopilot_off(ctx,state)
  return 'clear '..push(ctx,state)
 end
 autopilot_off(ctx,state)
 if beside>M.PLOT_THROUGH_LATERAL then
  return strafe(ctx,offset)
 end
 return push(ctx,state)
end

local function autopilot_way(ctx,state,target)
 state.way_readings=state.way_readings+1
 local stood=not ctx.C.IsAutoPilotActive() and state.autopilot and target.distance<M.PLOT_THROUGH_RANGE
 if stood then
  state.stalls=state.stalls+1
 end
 if state.stalls>=M.PLOT_THROUGH_STALLS or state.way_readings>=M.PLOT_THROUGH_WAY_READINGS then
  state.way=M.PLOT_WAY_KEYS
  state.autopilot=false
  return 'stalled next_way='..M.PLOT_WAY_KEYS
 end
 if not ctx.C.IsAutoPilotActive() then
  ctx.env.StartAutoPilot(target.lua)
  state.autopilot=true
  return 'autopilot again stalls='..state.stalls
 end
 return 'autopilot flying'
end

-- One reading of the fly-through; the action words (label first) for the bot's row.
function M.plot_fly_through(ctx,label,target)
 target=target or M.plot_current(ctx)
 ctx.guns(false)
 local state=through_state(ctx,target.digits)
 if not target.same_sector or target.distance<0 then
  autopilot_to(ctx,state,target)
  return label..' route'
 end
 if state.way==M.PLOT_WAY_AUTOPILOT then
  return label..' way=autopilot '..autopilot_way(ctx,state,target)
 end
 if target.distance>M.PLOT_THROUGH_RANGE then
  autopilot_to(ctx,state,target)
  return label..' approach'
 end
 local offset=M.plot_offset(ctx,target.id)
 if not offset then
  autopilot_to(ctx,state,target)
  return label..' no_offset'
 end
 return label..' way=keys '..keys_way(ctx,state,target,offset)
end
