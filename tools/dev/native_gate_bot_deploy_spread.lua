-- The deploy rule's patterns (tools/dev/native_gate_bot_deploy.lua, rule deploy): where the next satellite of a
-- coverage objective and the next probe of a resource find go, and the flight there.
--   coverage   one satellite at the centre (the advanced one first, the basic one when that launch changed nothing);
--              the coverage it brings (the objective's progress, in per cent of the circle) gives the circle's radius
--              in radar ranges (coverage = (range / radius)^2 while the range is the smaller), and the next ones go to
--              the hexagon points at M.BOT_DEPLOY_HEX_FRACTION of that radius: three 120 degrees apart first (with
--              the centre they cover a circle of up to 1.07 advanced radar ranges, the largest GM_AchieveCoverage
--              level), then the three between them.
--   resource   one probe at the centre, then a spiral: rings of 6, 12 ... points M.BOT_DEPLOY_PROBE_SPACING probe
--              ranges apart (a hexagonal tiling of the probes' reach), M.BOT_DEPLOY_PROBE_RINGS rings.
-- The flight to a point (a leg), as a person flies across a sector without a map marker: the autopilot to the object
-- of the sector (a station, a gate, a deployable: no ship, ships move) whose bearing from the ship is nearest the
-- point's (within M.BOT_DEPLOY_HEADING_MAX degrees) among those at least M.BOT_DEPLOY_HEADING_REACH of the point's
-- distance away (a nearer one would stop the autopilot short of the point), chosen again at every reading, until the
-- ship is within the point's tolerance, has passed its nearest approach (the distance fell by M.BOT_DEPLOY_LEG_FALL
-- and then grew past its least), or M.BOT_DEPLOY_LEG_READINGS readings went by; then the autopilot stops and the unit
-- is launched there. A leg with no heading object, or whose autopilot stopped without the distance falling, ends
-- without a launch: the next reading flies to the next point. Calls: StartAutoPilot, StopAutoPilot (captured, the
-- autopilot family); reads: GetObjectPositionInSector (sector frame, metres), GetContainedObjectsByOwner, GetMacroData (radar and probe ranges).
-- (A course plotted to a point, SetGuidance, would be a person's map click, but it stays local and replaces the
-- mission's guidance; see the core's dock_fly notes: players 2..N get no guidance mission from it.)
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

if not pcall(ffi.typeof,'UIPosRot') then
 pcall(ffi.cdef,'typedef struct {float x,y,z,yaw,pitch,roll;} UIPosRot;')
end
pcall(ffi.cdef,'UIPosRot GetObjectPositionInSector(UniverseID objectid);')

-- The kind and the macros (in the order tried at the centre) of each pattern.
M.BOT_DEPLOY_SPREAD={
 coverage={kind='satellite',macros={'eq_arg_satellite_02_macro','eq_arg_satellite_01_macro'}},
 resource={kind='probe',macros={'eq_arg_resourceprobe_01_macro'}},
}
M.BOT_DEPLOY_HEXAGON={0,120,240,60,180,300}  -- degrees from the ship's heading at the centre, in launch order
M.BOT_DEPLOY_HEX_FRACTION=0.5      -- the hexagon points' distance from the centre, in coverage radii
M.BOT_DEPLOY_COVER_GUESS=1.07      -- the coverage radius in radar ranges when the centre's coverage reads nothing
M.BOT_DEPLOY_SAT_RANGE_GUESS=30000 -- metres: a satellite's radar range when X4's macro data cannot be read
M.BOT_DEPLOY_PROBE_RANGE_GUESS=50000 -- metres: a probe's reach when X4's macro data cannot be read
M.BOT_DEPLOY_PROBE_RINGS=2
M.BOT_DEPLOY_PROBE_SPACING=1.7     -- probe ranges between two rings (sqrt(3): a hexagonal tiling of the reach)
M.BOT_DEPLOY_NEAR_FRACTION=0.15    -- a point is reached within this share of the pattern's spacing
M.BOT_DEPLOY_NEAR_MIN=2000         -- metres: and never closer than this
M.BOT_DEPLOY_LEG_READINGS=90       -- readings a leg may take before the unit is launched where the ship is
M.BOT_DEPLOY_HEADING_MAX=35        -- degrees between the point's bearing and a heading object's
M.BOT_DEPLOY_HEADING_MIN=3000      -- metres: an object nearer than this gives no steady bearing
M.BOT_DEPLOY_HEADING_REACH=0.8     -- a heading object is at least this share of the point's distance away
M.BOT_DEPLOY_LEG_FALL=500          -- metres the distance must fall in a leg before the ship can pass the point
-- The owners of the objects that may serve as headings (the player's own deployables among them).
M.BOT_DEPLOY_FACTIONS={'player','ownerless','argon','antigone','paranid','holyorder','alliance','teladi','ministry',
 'split','freesplit','court','fallensplit','terran','pioneers','boron','hatikvah','scaleplate','buccaneers','yaki',
 'xenon','khaak','trinity','kaori','loanshark','scavenger','smuggler','outlaw','criminal','civilian'}

-- ---------------------------------------------------------------------------------------------------------------------
-- Positions (sector frame, metres).

-- An object's position in its sector {x, y, z, yaw}, or nil when it cannot be read.
function M.deploy_position(ctx,id)
 local ok,pose=pcall(ctx.C.GetObjectPositionInSector,id)
 if not ok or pose==nil then
  return nil
 end
 return {x=tonumber(pose.x) or 0,y=tonumber(pose.y) or 0,z=tonumber(pose.z) or 0,yaw=tonumber(pose.yaw) or 0}
end

function M.deploy_offset(from,to)
 return {x=to.x-from.x,y=to.y-from.y,z=to.z-from.z}
end

function M.deploy_length(vector)
 return math.sqrt(vector.x*vector.x+vector.y*vector.y+vector.z*vector.z)
end

-- A point at a distance from the centre, at an angle from the heading (yaw: 0 along +z, as X4's yaw).
function M.deploy_point(centre,heading,degrees,distance)
 local angle=heading+math.rad(degrees)
 return {x=centre.x+distance*math.sin(angle),y=centre.y,z=centre.z+distance*math.cos(angle)}
end

-- A range of a macro from X4's macro data (metres), or the guess.
function M.deploy_macro_range(ctx,macro,property,guess)
 local ok,range=pcall(ctx.env.GetMacroData,macro,property)
 range=ok and tonumber(range) or nil
 if range and range>0 then
  return range
 end
 return guess
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The patterns.

-- The coverage circle's radius (metres) from the coverage the centre's satellite brought (per cent of the circle).
function M.deploy_coverage_radius(range,coverage)
 if coverage and coverage>0 and coverage<100 then
  return range/math.sqrt(coverage/100)
 end
 return range*M.BOT_DEPLOY_COVER_GUESS
end

-- The hexagon points of a coverage objective around the centre.
function M.deploy_hexagon(ctx,S)
 local range=M.deploy_macro_range(ctx,S.spot_macro,'maxradarrange',M.BOT_DEPLOY_SAT_RANGE_GUESS)
 local radius=M.deploy_coverage_radius(range,S.centre_progress)
 local distance=radius*M.BOT_DEPLOY_HEX_FRACTION
 local points={}
 for _,degrees in ipairs(M.BOT_DEPLOY_HEXAGON) do
  points[#points+1]=M.deploy_point(S.centre,S.centre.yaw,degrees,distance)
 end
 S.near=math.max(M.BOT_DEPLOY_NEAR_MIN,distance*M.BOT_DEPLOY_NEAR_FRACTION)
 S.pattern_spacing=distance
 return points
end

-- The spiral of a resource find around the centre: ring after ring, each point next to the one before.
function M.deploy_spiral(ctx,S)
 local range=M.deploy_macro_range(ctx,S.spot_macro,'resourcedetectionrange',M.BOT_DEPLOY_PROBE_RANGE_GUESS)
 local spacing=range*M.BOT_DEPLOY_PROBE_SPACING
 local points={}
 for ring=1,M.BOT_DEPLOY_PROBE_RINGS do
  local count=6*ring
  for i=0,count-1 do
   points[#points+1]=M.deploy_point(S.centre,S.centre.yaw,360*i/count,spacing*ring)
  end
 end
 S.near=math.max(M.BOT_DEPLOY_NEAR_MIN,spacing*M.BOT_DEPLOY_NEAR_FRACTION)
 S.pattern_spacing=spacing
 return points
end

-- The units a pattern takes in all (the stock cheat's count).
function M.deploy_pattern_units(mode)
 if mode=='coverage' then
  return 1+#M.BOT_DEPLOY_HEXAGON
 end
 return 1+3*M.BOT_DEPLOY_PROBE_RINGS*(M.BOT_DEPLOY_PROBE_RINGS+1)
end

-- A new find step: its own centre and its own search. A leg under way stops its autopilot, so that the guidance
-- autopilot of the new step is asked at once (a ToggleAutoPilot while the leg's autopilot runs would switch it off).
function M.deploy_spread_reset(ctx,S,key)
 if S.leg and ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 S.step_key=key
 S.skip_spot=nil
 S.spot=0
 S.spot_way=1
 S.spot_macro=nil
 S.points=nil
 S.centre=nil
 S.centre_progress=nil
 S.leg=nil
 S.launched_mark=nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The flight to a point.

-- The object of the ship's sector whose bearing is nearest the point's: {lua, id, digits, cosine}, or nil.
function M.deploy_heading(ctx,here,point)
 local _,sector=M.deploy_ship_sector(ctx)
 if not sector then
  return nil
 end
 local want=M.deploy_offset(here,point)
 local want_length=M.deploy_length(want)
 if want_length<=0 then
  return nil
 end
 local least=math.cos(math.rad(M.BOT_DEPLOY_HEADING_MAX))
 local best
 for _,faction in ipairs(M.BOT_DEPLOY_FACTIONS) do
  local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,faction,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local candidate=M.deploy_heading_candidate(ctx,object,here,want,want_length)
   if candidate and candidate.cosine>=least and (not best or candidate.cosine>best.cosine) then
    best=candidate
   end
  end
 end
 return best
end

-- One object as a heading: its bearing's cosine to the wanted one, or nil (a ship, too near, nearer than the point
-- by more than M.BOT_DEPLOY_HEADING_REACH allows, no position).
function M.deploy_heading_candidate(ctx,object,here,want,want_length)
 local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
 local id=ctx.u64(digits)
 if ctx.C.IsComponentClass(id,'ship') then
  return nil
 end
 local there=M.deploy_position(ctx,id)
 if not there then
  return nil
 end
 local towards=M.deploy_offset(here,there)
 local length=M.deploy_length(towards)
 if length<M.BOT_DEPLOY_HEADING_MIN then
  return nil
 end
 if length<want_length*M.BOT_DEPLOY_HEADING_REACH then
  return nil
 end
 local dot=towards.x*want.x+towards.y*want.y+towards.z*want.z
 return {lua=object,id=id,digits=digits,cosine=dot/(length*want_length)}
end

-- Ends the leg: the autopilot stops, the unit goes out at the next reading.
function M.deploy_leg_end(ctx,S)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 S.leg=nil
end

-- Ends the leg without a launch (no heading object, or the autopilot stopped short): the next reading flies to the
-- pattern's next point.
function M.deploy_leg_skip(ctx,S,why)
 local index=S.leg.index
 M.deploy_leg_end(ctx,S)
 S.skip_spot=true
 return 'leg point='..index..' '..why..' next'
end

-- Whether the ship is where the leg's unit goes: within the point's tolerance, past its nearest approach (the
-- distance fell by M.BOT_DEPLOY_LEG_FALL since the leg began, then grew past its least: not a ship still moving the
-- old way at the leg's start), or out of readings.
function M.deploy_leg_arrived(leg,distance)
 if distance<=leg.near then
  return true
 end
 if leg.readings>M.BOT_DEPLOY_LEG_READINGS then
  return true
 end
 local fell=leg.start-leg.least>=M.BOT_DEPLOY_LEG_FALL
 return fell and distance>leg.least+M.BOT_RECEDE
end

-- Whether the leg's autopilot stopped short: off since the last reading, and the distance did not fall.
function M.deploy_leg_stalled(ctx,leg,distance)
 if leg.last==nil or ctx.C.IsAutoPilotActive() then
  return false
 end
 return distance>=leg.last-M.BOT_RECEDE
end

-- One reading of a leg: the action text, or nil when the leg is over (the ship is where the unit goes).
function M.deploy_leg_step(ctx,S)
 local leg=S.leg
 local here=M.deploy_position(ctx,ctx.own_ship())
 if not here then
  M.deploy_leg_end(ctx,S)
  return nil
 end
 local distance=M.deploy_length(M.deploy_offset(here,leg.point))
 leg.readings=leg.readings+1
 leg.start=leg.start or distance
 leg.least=math.min(leg.least or distance,distance)
 if M.deploy_leg_arrived(leg,distance) then
  M.deploy_leg_end(ctx,S)
  return nil
 end
 if M.deploy_leg_stalled(ctx,leg,distance) then
  return M.deploy_leg_skip(ctx,S,'stalled')
 end
 leg.last=distance
 local heading=M.deploy_heading(ctx,here,leg.point)
 if not heading then
  return M.deploy_leg_skip(ctx,S,'no_heading')
 end
 if heading.digits~=leg.heading or not ctx.C.IsAutoPilotActive() then
  leg.heading=heading.digits
  ctx.env.StartAutoPilot(heading.lua)
 end
 return 'leg point='..leg.index..' heading='..heading.digits..' distance='..math.floor(distance)
end

-- The next point of the pattern: its leg's first reading (an action text), or nil when the ship is there already.
function M.deploy_next_spot(ctx,S,mode)
 if not S.points then
  S.points={}
  if S.centre then
   S.points=mode=='coverage' and M.deploy_hexagon(ctx,S) or M.deploy_spiral(ctx,S)
  end
 end
 S.spot=S.spot+1
 local point=S.points[S.spot]
 if not point then
  return 'pattern_done spots='..#S.points
 end
 S.leg={index=S.spot,point=point,near=S.near,readings=0}
 return M.deploy_leg_step(ctx,S)
end

-- One reading of a coverage or resource objective inside its area: the next unit, or the flight to its point.
function M.deploy_spread(ctx,S,mode,feedback,mark)
 local plan=M.BOT_DEPLOY_SPREAD[mode]
 if S.skip_spot then
  S.skip_spot=nil
  feedback='moved'             -- the last leg ended without a launch: on to the next point
 end
 if feedback=='moved' or feedback=='stale' then
  -- blind (no progress shown) a stale launch says nothing about the macro: the advanced satellite stays
  local other_macro=S.spot==0 and feedback=='stale' and S.spot_way<#plan.macros and not S.blind
  if other_macro then
   S.spot_way=S.spot_way+1     -- the centre's launch changed nothing: the other macro there
  else
   if S.spot==0 then
    S.spot_macro=plan.macros[S.spot_way]
    S.centre_progress=ctx.current
   end
   local moving=M.deploy_next_spot(ctx,S,mode)
   if moving then
    return moving
   end
  end
 end
 if S.points and S.spot>#S.points then
  return 'pattern_done spots='..#S.points
 end
 if S.spot==0 and not S.centre then
  S.centre=M.deploy_position(ctx,ctx.own_ship())
 end
 local macro=S.spot==0 and plan.macros[S.spot_way] or S.spot_macro
 local stocked=M.deploy_stock(ctx,S,plan.kind,macro,M.deploy_pattern_units(mode))
 if stocked then
  return stocked..' spot='..S.spot
 end
 return M.deploy_launch(ctx,S,plan.kind,macro,mark)..' spot='..S.spot
end
