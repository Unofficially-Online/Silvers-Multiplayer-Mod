-- Track and follow (rules of the mission bot, tools/dev/native_gate_mission_bot.lua): a guidance that moves, a ship to
-- follow to its end, and a ship to track unseen. Three kinds of objective the built-ins played wrong (23 Nov):
--  * GM_TrackShip ("Find: Tagged ship", type generic/intelligence, objective find at a sector with an offset): the
--    mission moves its guidance from tracker point to tracker point with the same objective text. The guidance
--    autopilot (Shift+A) flies to the point it had when it was asked (the autopilot's target is resolved from the
--    guidance on the capturing client and travels with the event, presentation/ui/replay/ui_replay.h), so it stops at the old point;
--    rule place took that for 'guidance arrived' and, 'intelligence' being a deploy word, stocked and launched
--    satellites, a beacon, probes, mines and laser towers on the target ship's path (run 20261123-191505, mission
--    1561319: guidance_flying for 116 s, then stock_deployables and one launch every three readings). After three
--    points the objective becomes a flyto on the ship (success within 8 km; destroying it fails the mission).
--  * the course (emergent 'guidance', maintype guidance, Plot course / guidance_set / guidance_slot): Shift+A for every
--    target class until the course is gone. The built-ins stop the autopilot 1.5 or 6 km from the centre (rule near),
--    which can leave the course on (it ends within 1 km of the bounding box), and fire at an enemy target (rule fight).
--  * a track objective (objective.track: the covert operations' repair ship, Ch3_FollowShip): stay unseen behind it,
--    farther than 12 km (6 checks of 3 s under it spook it) and nearer than 80 km (lost).
-- Rule track (order 95), what a person does:
--  guidance moving (intelligence + objective find at a place, or a course to a place or an object): Shift+A
--    (ToggleAutoPilot) whenever the autopilot is off, at once, never deploy, never shoot. The guidance moved: the
--    objective's timer jumped up (RML_TrackShip sets each point with an end time that only grows; whether the FFI's
--    timeout counts down or holds the end time, a jump up is a new set_objective; not seen live yet), the objective
--    target, the course's component or the objective text changed, or the objective is new. Then an autopilot still
--    flying elsewhere is stopped (StopAutoPilot) and asked again at the next reading, once the stop has been applied
--    (a ToggleAutoPilot in the same reading would find it still flying and stop it a second time).
--    Feedback: an ask after which the autopilot is still off for M.BOT_TRY_READINGS readings (or, for an object, the
--    distance has not dropped by more than M.BOT_TRACK_GAIN) makes room for the next way: Shift+A, the autopilot to
--    the objective's target (StartAutoPilot, the map's "fly to"), and for an object the throttle keys (taps of
--    accelerate, at most M.BOT_TAPS, and of decelerate when the distance grows).
--  ship to follow (intelligence + objective flyto on a ship): the autopilot on the ship, asked again while it is off;
--    never the guns, never the scan. Two missions set such a step: GM_TrackShip's detection step (success within
--    8 km) and GM_Scan's RML_FlyTo step (fly within 15 km of the ship to scan; the scan step after it is an
--    objective scan, which rule scan or bot/scan answers). Taking GM_Scan's fly-to here keeps the built-in fight
--    rule from firing at a hostile scan target on the way. Feedback: the autopilot still off M.BOT_TRY_READINGS
--    readings after the asks, the next way: Shift+A (the guidance of a flyto leads to the ship), then the
--    autopilot on the ship again.
-- Rule track_band (order 96), a track objective on a ship or another object: a distance band, steered by the
--   autopilot only (the throttle keys change the speed along the heading the autopilot left, never the heading).
--   Farther than M.BOT_TRACK_FAR or in another sector: the autopilot on it. The autopilot on it ends inside
--   M.BOT_TRACK_HOLD once the distance stops growing (the autopilot has turned the ship towards it). The motion is
--   read from the ship's own position between readings against the line to the tracked ship ('toward', 'away' or
--   unknown; GetObjectPositionInSector). Nearer than M.BOT_TRACK_NEAR (too close; covert ops counts 6 checks of
--   3 s under 12 km as spooked): ways, the next one after M.BOT_TRY_READINGS readings in which the distance did not
--   grow: 'brake' (taps of decelerate, down to M.BOT_TAPS below the autopilot's speed: into reverse thrust), then
--   'away' (the autopilot to the gate, highway gate or station of the sector that lies farthest on the side away
--   from the ship, M.BOT_TRACK_AWAY_MIN or more from the player's ship, until the ship is M.BOT_TRACK_HOLD from it
--   again; no way out: the brake goes on). Whether a decelerate tap at standstill gives reverse thrust is not seen
--   live.
--   In the band and receding: farther than M.BOT_TRACK_HOLD, or not moving toward it (after the away flight, or the
--   ship has passed it), the autopilot on it again (it turns the ship); moving toward it, a tap of accelerate (at
--   most M.BOT_TAPS), and when the distance still grows M.BOT_TRY_READINGS readings after the taps the autopilot
--   instead. In the band, moving toward it and closing: a tap of decelerate (faster than the one it tracks).
-- Order 95/96: before place (100: it would deploy on a track mission), approach/fight/scan/near (300-900: they stop
-- short, close in, fire at or scan the ship to follow), after hunt (90: a fight objective without a target; a track or
-- course objective has no fight word, so the two never meet and hunt stays first wherever it applies). The other rules
-- at 95 (deploy, handin, mining, plot_race_start, plot_terraforming_project, scan_any, search, tutorial_hold) share no
-- case with it, so no tie is broken by name: search leaves out the intelligence and guidance missions, scan_any wants
-- objective scan, a find whose step names a mineable ware is deploy's resource search (this rule steps aside for it),
-- hunt needs a fight word. The hold (98) comes after it.
-- Calls (all captured by the UI replay families, all the bot's known good ones): ToggleAutoPilot, StartAutoPilot,
-- StopAutoPilot (autopilot family), the throttle keys through gate.pilot_stock_inject (ctx.tap), the guns off
-- (gate.pilot_aim_script through ctx.guns). Reads: IsAutoPilotActive, GetMissionIDObjective2 (the timer),
-- GetActiveGuidanceMissionComponent, GetContainedObjectsByOwner, GetObjectPositionInSector, IsComponentClass, the
-- bot's ctx (objective type of the objective reader, distance, sector).
-- State (ctx.state): track_mission, track_key, track_timer, track_points, track_way, track_wait, track_mark,
-- track_asked, track_stop, track_mark_was, track_throttle_taps, track_ship, track_ship_way, track_ship_wait,
-- track_band_was, track_band_taps, track_band_flight, track_band_here, track_band_way, track_band_wait,
-- track_band_behind, track_band_away.
local M=X4LAN_MISSION_BOT

M.BOT_TRACK_NEAR=15000      -- metres: nearer to a ship to track is too close: brake, then away (12 km spooks it)
M.BOT_TRACK_HOLD=30000      -- metres: the autopilot on the tracked ship ends inside this
M.BOT_TRACK_FAR=50000       -- metres: farther (or another sector): the autopilot on it again (80 km loses it)
-- metres the distance to a course's object must drop between readings to count as moving (a few throttle taps at
-- low speed close little more than this in a reading)
M.BOT_TRACK_GAIN=M.BOT_RECEDE
M.BOT_TRACK_TIMER_JUMP=1.0  -- seconds the objective's timer may grow before it counts as a new point
M.BOT_TRACK_WAYS={'guidance','target','throttle'}
M.BOT_TRACK_SHIP_WAYS={'autopilot','guidance'}
M.BOT_TRACK_BAND_WAYS={'brake','away'}
-- metres: a way out nearer than this is no way away. Farther than M.BOT_TRACK_HOLD on the far side, the away flight
-- ends (M.BOT_TRACK_HOLD from the tracked ship) before the ship reaches it, so it never jumps through a gate
M.BOT_TRACK_AWAY_MIN=M.BOT_TRACK_HOLD+10000
M.BOT_TRACK_AWAY_COS=0.3    -- a way out must lie this much on the side away from the tracked ship (cosine)
M.BOT_TRACK_MOVED=20        -- metres the ship must move between readings for its motion to count
M.BOT_TRACK_AWAY_CLASSES={'gate','highwayentrygate','station'}
-- the owners whose gates and stations can be a way away (gates are ownerless)
M.BOT_TRACK_AWAY_OWNERS={'ownerless','argon','antigone','hatikvah','teladi','ministry','paranid','holyorder',
 'alliance','split','freesplit','terran','pioneers','boron','court','trinity','scaleplate'}

-- What kind of tracking this objective is: 'guidance' (a moving guidance or a course), 'ship' (follow the ship to the
-- mission's end), 'band' (track it unseen), or nil.
function M.track_kind(ctx)
 if not ctx.has_ship or ctx.kind=='none' or type(ctx.words)~='table' then
  return nil
 end
 local objective=ctx.objective_type or ''
 if objective=='track' and ctx.kind=='object' then
  return 'band'
 end
 if ctx.words.guidance then
  return 'guidance'
 end
 if ctx.words.intelligence and not M.any(ctx.words,M.BOT_FIGHT_WORDS) then
  -- a find whose step names a mineable ware is the deploy rule's resource search (its probes), not a guidance to follow
  local resource=type(M.deploy_mode)=='function' and M.deploy_mode(ctx)=='resource'
  if objective=='find' and ctx.kind=='place' and not resource then
   return 'guidance'
  end
  if objective=='flyto' and ctx.kind=='object' and ctx.class=='ship' then
   return 'ship'
  end
 end
 return nil
end

-- The objective's timer (GetMissionIDObjective2's timeout), nil when it has none.
local function timer(ctx)
 local ok,objective=pcall(ctx.C.GetMissionIDObjective2,ctx.mid)
 local value=ok and objective~=nil and tonumber(objective.timeout) or nil
 if value==nil or value<0 then
  return nil
 end
 return value
end

-- The course's component (the map's GetActiveGuidanceMissionComponent) as digits, '0' for none.
local function course(ctx)
 local get=ctx.env.GetActiveGuidanceMissionComponent
 if not get then
  return '0'
 end
 local ok,component=pcall(get)
 if not ok or component==nil or component==0 then
  return '0'
 end
 local ok2,digits=pcall(ctx.env.ConvertIDTo64Bit,component)
 return ok2 and ctx.plain(digits) or ctx.plain(component)
end

-- Whether the guidance moved since the last reading: a new target, course component or text, or a timer that grew
-- (a new mission starts the count of points again).
local function moved(ctx)
 local state=ctx.state
 local key=ctx.target_id..'|'..course(ctx)..'|'..ctx.text
 local now=timer(ctx)
 local was=state.track_timer
 state.track_timer=now
 local fresh=state.track_key==nil or state.track_mission~=ctx.mission.id
 local changed=not fresh and state.track_key~=key
 state.track_key=key
 state.track_mission=ctx.mission.id
 if fresh then
  state.track_points=0
  return true
 end
 if changed or (now and was and now>was+M.BOT_TRACK_TIMER_JUMP) then
  state.track_points=(state.track_points or 0)+1
  return true
 end
 return false
end

-- The ways to get the ship going again, the next one when the last did not move it.
local function next_way(ctx,ways)
 local state=ctx.state
 state.track_way=(state.track_way or 1)%#ways+1
 state.track_wait=0
 state.track_mark=nil
 state.track_mark_was=nil
 state.track_throttle_taps=nil
end

-- The guidance flight: Shift+A whenever the autopilot is off; a moved guidance stops an autopilot that flies to the
-- old point, asked again at the next reading.
local function follow_guidance(ctx)
 local state=ctx.state
 local C=ctx.C
 local env=ctx.env
 local object=ctx.kind=='object' and ctx.same_sector and ctx.distance>=0
 local ways=object and M.BOT_TRACK_WAYS or {M.BOT_TRACK_WAYS[1],M.BOT_TRACK_WAYS[2]}
 local new=moved(ctx)
 local point=' point='..(state.track_points or 0)
 if new then
  state.track_way=1
  state.track_wait=0
  state.track_mark=nil
  state.track_mark_was=nil
  state.track_throttle_taps=nil
  state.track_asked=false
 end
 if C.IsAutoPilotActive() then
  state.track_wait=0
  -- a new point, or a new objective while an autopilot flies elsewhere (another rule's, or to the old point)
  if new and not state.track_stop then
   state.track_stop=true
   state.track_asked=false
   env.StopAutoPilot()
   return 'track guidance moved stop'..point
  end
  return 'track guidance flying'..point
 end
 state.track_stop=false
 -- off: did the last way move the ship (the autopilot ran; the object came nearer)?
 if object then
  if state.track_mark and ctx.distance<state.track_mark-M.BOT_TRACK_GAIN then
   state.track_wait=0
  elseif state.track_asked or state.track_mark then
   state.track_wait=(state.track_wait or 0)+1
  end
  state.track_mark=ctx.distance
 elseif state.track_asked then
  state.track_wait=(state.track_wait or 0)+1
 end
 if (state.track_wait or 0)>=M.BOT_TRY_READINGS then
  next_way(ctx,ways)
 end
 local way=ways[state.track_way or 1] or ways[1]
 state.track_asked=true
 if way=='guidance' then
  local answer=C.ToggleAutoPilot(false)
  return 'track guidance ask ok='..tostring(answer)..point
 end
 if way=='target' and tonumber(ctx.target)~=0 then
  state.follow=nil
  env.StartAutoPilot(ctx.target_lua or ctx.lua_id(ctx.target))
  return 'track target autopilot '..ctx.target_id..point
 end
 if way=='throttle' then
  local was=state.track_mark_was
  state.track_mark_was=ctx.distance
  local taps=state.track_throttle_taps or 0
  local distance=math.floor(ctx.distance)
  if was and ctx.distance>was+M.BOT_RECEDE then
   -- passed it or drifting off: take the speed back down
   ctx.tap(M.BOT_KEY_DECELERATE)
   state.track_throttle_taps=taps-1
   return 'track throttle brake distance='..distance..point
  end
  if taps>=M.BOT_TAPS then
   return 'track throttle hold distance='..distance..point
  end
  ctx.tap(M.BOT_KEY_ACCELERATE)
  state.track_throttle_taps=taps+1
  return 'track throttle accelerate distance='..distance..point
 end
 local answer=C.ToggleAutoPilot(false)
 return 'track guidance ask ok='..tostring(answer)..point
end

-- The ship to follow (TrackShip's detection step, GM_Scan's fly-to): the autopilot on it, again whenever it is off or
-- on another one. Asks that leave the autopilot off for M.BOT_TRY_READINGS readings: the next way (Shift+A, which
-- flies the flyto's guidance to the ship; then the autopilot on the ship again).
local function follow_ship(ctx)
 local state=ctx.state
 local distance=math.floor(ctx.distance)
 local flying=ctx.C.IsAutoPilotActive()
 if flying and state.track_ship==ctx.target_id then
  state.track_ship_wait=0
  return 'track ship following '..ctx.target_id..' distance='..distance
 end
 if state.track_ship~=ctx.target_id then
  -- a new ship, or the autopilot flies to another one: start with the autopilot on it
  state.track_ship=ctx.target_id
  state.track_ship_way=1
  state.track_ship_wait=0
 elseif not flying then
  -- asked at an earlier reading and still off
  state.track_ship_wait=(state.track_ship_wait or 0)+1
 end
 if state.track_ship_wait>=M.BOT_TRY_READINGS then
  state.track_ship_way=state.track_ship_way%#M.BOT_TRACK_SHIP_WAYS+1
  state.track_ship_wait=0
 end
 local way=M.BOT_TRACK_SHIP_WAYS[state.track_ship_way]
 if way=='guidance' then
  local answer=ctx.C.ToggleAutoPilot(false)
  return 'track ship guidance ask ok='..tostring(answer)..' '..ctx.target_id..' distance='..distance
 end
 state.follow=nil
 ctx.env.StartAutoPilot(ctx.target_lua)
 return 'track ship autopilot '..ctx.target_id..' distance='..distance
end

M.rule{name='track',order=95,
 when=function(ctx)
  local kind=M.track_kind(ctx)
  return kind=='guidance' or kind=='ship'
 end,
 act=function(ctx)
  ctx.guns(false)
  if M.track_kind(ctx)=='ship' then
   return follow_ship(ctx)
  end
  return follow_guidance(ctx)
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The band behind a ship to track unseen.

-- A position in its sector {x, y, z}, nil when it cannot be read.
local function position(ctx,id)
 local ok,pose=pcall(ctx.C.GetObjectPositionInSector,id)
 if not ok or pose==nil then
  return nil
 end
 local x=tonumber(pose.x)
 local y=tonumber(pose.y)
 local z=tonumber(pose.z)
 if not (x and y and z) then
  return nil
 end
 return {x=x,y=y,z=z}
end

local function difference(a,b)
 return {x=a.x-b.x,y=a.y-b.y,z=a.z-b.z}
end

local function length(vector)
 return math.sqrt(vector.x*vector.x+vector.y*vector.y+vector.z*vector.z)
end

local function away_class(ctx,id)
 for _,class in ipairs(M.BOT_TRACK_AWAY_CLASSES) do
  if ctx.C.IsComponentClass(id,class) then
   return class
  end
 end
 return nil
end

-- The way away from the tracked ship: the gate, highway gate or station of the player's sector that lies most on
-- the far side of the player's ship from it, at least M.BOT_TRACK_AWAY_MIN away: {lua, digits, class}, or nil.
function M.track_away_point(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 local here=position(ctx,ctx.ship)
 local there=position(ctx,ctx.target)
 if not ok or not sector or not here or not there then
  return nil
 end
 local towards=difference(there,here)
 local towards_length=length(towards)
 if towards_length<1 then
  return nil
 end
 local skip={[ctx.plain(ctx.ship)]=true,[ctx.target_id]=true}
 local best
 for _,owner in ipairs(M.BOT_TRACK_AWAY_OWNERS) do
  local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,owner,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
   local id=ctx.u64(digits)
   local class=not skip[digits] and away_class(ctx,id)
   local spot=class and position(ctx,id)
   if spot then
    skip[digits]=true
    local leg=difference(spot,here)
    local leg_length=length(leg)
    local dot=leg.x*towards.x+leg.y*towards.y+leg.z*towards.z
    -- the cosine of the leg to it against the line to the tracked ship: -1 is straight away
    local cosine=1
    if leg_length>0 then
     cosine=dot/(leg_length*towards_length)
    end
    local far_enough=leg_length>=M.BOT_TRACK_AWAY_MIN
    local away=cosine<=-M.BOT_TRACK_AWAY_COS
    if far_enough and away and (not best or cosine<best.cosine) then
     best={lua=object,digits=digits,class=class,cosine=cosine}
    end
   end
  end
 end
 return best
end

-- The autopilot on the tracked ship (it also turns the ship towards it); the throttle taps start again from its speed.
local function band_autopilot(ctx,label,distance)
 local state=ctx.state
 state.track_band_flight='ship'
 state.track_band_taps=0
 state.track_band_behind=0
 state.follow=nil
 ctx.env.StartAutoPilot(ctx.target_lua)
 return 'track band '..label..' autopilot distance='..distance
end

-- The autopilot flies: on the tracked ship it ends inside M.BOT_TRACK_HOLD once it heads for it (the distance stops
-- growing), or at once when too close; the away flight ends M.BOT_TRACK_HOLD from it.
local function band_flying(ctx,distance,was)
 local state=ctx.state
 local d=math.floor(distance)
 if state.track_band_flight=='away' then
  if distance>=M.BOT_TRACK_HOLD then
   state.track_band_flight=nil
   state.track_band_taps=0
   ctx.env.StopAutoPilot()
   return 'track band away done stop_autopilot distance='..d
  end
  return 'track band away flying '..(state.track_band_away or '?')..' distance='..d
 end
 -- the autopilot on the ship, or another rule's flight
 local heading_in=was==nil or distance<=was
 if distance<M.BOT_TRACK_NEAR or (distance<=M.BOT_TRACK_HOLD and heading_in) then
  state.track_band_flight=nil
  state.track_band_taps=0
  state.track_band_behind=0
  ctx.env.StopAutoPilot()
  return 'track band hold stop_autopilot distance='..d
 end
 return 'track band catching_up distance='..d
end

-- Too close: the ways, the next one after M.BOT_TRY_READINGS readings in which the distance did not grow.
local function band_too_close(ctx,distance,was)
 local state=ctx.state
 local d=math.floor(distance)
 local growing=was~=nil and distance>was+M.BOT_RECEDE
 if growing then
  state.track_band_wait=0
 else
  state.track_band_wait=(state.track_band_wait or 0)+1
 end
 if state.track_band_wait>M.BOT_TRY_READINGS then
  state.track_band_way=(state.track_band_way or 1)%#M.BOT_TRACK_BAND_WAYS+1
  state.track_band_wait=1
 end
 local way=M.BOT_TRACK_BAND_WAYS[state.track_band_way or 1]
 if way=='away' then
  local point=M.track_away_point(ctx)
  if point then
   state.track_band_flight='away'
   state.track_band_away=point.class..'_'..point.digits
   state.follow=nil
   ctx.env.StartAutoPilot(point.lua)
   return 'track band too_close away '..state.track_band_away..' distance='..d
  end
  -- no way out in the sector: the brake goes on
 end
 if growing then
  return 'track band too_close opening taps='..state.track_band_taps..' distance='..d
 end
 if state.track_band_taps<=-M.BOT_TAPS then
  return 'track band too_close reverse taps='..state.track_band_taps..' distance='..d
 end
 ctx.tap(M.BOT_KEY_DECELERATE)
 state.track_band_taps=state.track_band_taps-1
 return 'track band too_close brake taps='..state.track_band_taps..' distance='..d
end

-- How the player's ship moved since the last reading against the line to the tracked ship: 'toward' (it flies
-- towards it), 'away' (it has passed it, or flies away from it), nil (standing, or the positions cannot be read).
local function band_motion(ctx)
 local state=ctx.state
 local here=position(ctx,ctx.ship)
 local there=position(ctx,ctx.target)
 local before=state.track_band_here
 state.track_band_here=here
 if not here or not there or not before then
  return nil
 end
 local moved=difference(here,before)
 local towards=difference(there,here)
 local moved_length=length(moved)
 local towards_length=length(towards)
 if moved_length<M.BOT_TRACK_MOVED or towards_length<1 then
  return nil
 end
 local dot=moved.x*towards.x+moved.y*towards.y+moved.z*towards.z
 local cosine=dot/(moved_length*towards_length)
 if cosine>=M.BOT_TRACK_AWAY_COS then
  return 'toward'
 end
 if cosine<=-M.BOT_TRACK_AWAY_COS then
  return 'away'
 end
 return nil
end

-- Falling behind in the band: the accelerate taps only while the ship flies towards the tracked one (the heading the
-- autopilot left); otherwise (passed it, after the away flight, flying across), or when the distance still grows
-- after M.BOT_TRY_READINGS taps, the autopilot turns it.
local function band_behind(ctx,distance,motion)
 local state=ctx.state
 local d=math.floor(distance)
 if distance>M.BOT_TRACK_HOLD then
  return band_autopilot(ctx,'behind',d)
 end
 if motion~='toward' then
  return band_autopilot(ctx,'behind '..(motion or 'unknown')..'_heading',d)
 end
 state.track_band_behind=(state.track_band_behind or 0)+1
 if state.track_band_behind>M.BOT_TRY_READINGS or state.track_band_taps>=M.BOT_TAPS then
  -- the taps did not hold it: the heading is not the ship's
  return band_autopilot(ctx,'behind still_receding',d)
 end
 ctx.tap(M.BOT_KEY_ACCELERATE)
 state.track_band_taps=state.track_band_taps+1
 return 'track band behind accelerate taps='..state.track_band_taps..' distance='..d
end

-- In the band, the autopilot off: keep the ship behind the tracked one.
local function band_keep(ctx,distance,was,motion)
 local state=ctx.state
 local d=math.floor(distance)
 local receding=was~=nil and distance>was+M.BOT_RECEDE
 local closing=was~=nil and distance<was-M.BOT_RECEDE
 if receding then
  return band_behind(ctx,distance,motion)
 end
 state.track_band_behind=0
 if closing and motion=='toward' and state.track_band_taps>-M.BOT_TAPS then
  -- faster than the tracked ship: take the speed down before the low bound
  ctx.tap(M.BOT_KEY_DECELERATE)
  state.track_band_taps=state.track_band_taps-1
  return 'track band closing brake taps='..state.track_band_taps..' distance='..d
 end
 return 'track band hold distance='..d
end

M.rule{name='track_band',order=96,
 when=function(ctx)
  return M.track_kind(ctx)=='band'
 end,
 act=function(ctx)
  local state=ctx.state
  ctx.guns(false)
  local distance=ctx.distance
  local was=state.track_band_was
  state.track_band_was=distance
  if distance<0 then
   -- another sector: no distance to compare with at the next reading
   state.track_band_was=nil
  end
  state.track_band_taps=state.track_band_taps or 0
  local motion=band_motion(ctx)
  local flying=ctx.C.IsAutoPilotActive()
  if not ctx.same_sector or distance<0 or distance>M.BOT_TRACK_FAR then
   if flying and state.track_band_flight=='ship' then
    return 'track band far following distance='..math.floor(distance)
   end
   return band_autopilot(ctx,'far',math.floor(distance))
  end
  if flying then
   return band_flying(ctx,distance,was)
  end
  state.track_band_flight=nil
  if distance<M.BOT_TRACK_NEAR then
   return band_too_close(ctx,distance,was)
  end
  state.track_band_way=1
  state.track_band_wait=0
  return band_keep(ctx,distance,was,motion)
 end}
