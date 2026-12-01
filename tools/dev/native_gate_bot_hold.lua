-- The hold (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 98): patrol, wait and await
-- objectives, and a defend objective at a place. A person given such an objective goes to the area once and then stays
-- there until the mission moves on: no undock, no chase, no talk, guns only when something shoots at the ship.
--
-- Why a rule of its own (live, 23 Nov, "Patrol: Sacred Relic", GM_Patrol variant 3, run 20261123-184248): the guidance
-- flight of rule 'place' reached the patrol sector, then asked the autopilot again every six readings for as long as
-- the objective stood ('guidance again' / 'guidance arrived' for two minutes), and the 20-minute patrol timer counts
-- only while the ship stays in the sector. Passenger missions (rml_transport_passengers_v2, gm_transport_passengers)
-- show "Wait for him to disembark" with the passenger as the target: rule 'npc' would talk to that passenger.
--
-- Which objectives (ctx.objective_type of the objective reader, X4's GetActiveObjectiveType):
--   patrol         GM_Patrol 1..3 (RML_Patrol: a sector, or a station with a 30 or 40 km radius), story patrols
--   wait, await    passengers boarding or leaving, a barter's wait, story pauses
--   defend         only at a place (crisis_xenon_khaak_combo: defend the sector; its InvasionEnded counts the
--                  mission completed only with a kill by the player, so inside the sector the rule hunts); a defend of
--                  ships is a fight
-- With no objective type read, the mission type word 'patrol' (missiontype.patrol, live 'generic/patrol') counts as a
-- patrol. Any other objective type (undock, flyto, custom ...) is left to the other rules.
--
-- What it does, by the objective's target:
--   a sector, zone or cluster    outside it: the guidance autopilot (Shift+A, ToggleAutoPilot), asked again every
--                                M.BOT_HOLD_AGAIN readings while the ship stands outside; inside: the guidance flight
--                                it asked for may finish, any other autopilot ends, leftover throttle taps are braked,
--                                and the ship stays. Outside, an autopilot it did not ask for ends first (the
--                                guidance is a toggle: Shift+A would turn that autopilot off, not start the guidance).
--                                Feedback for a patrol: the countdown (MissionObjective2.timeout, see below) once the
--                                arrival counted; while it has not been seen running after M.BOT_HOLD_CLOSER_READINGS
--                                readings in the sector, the guidance is asked again (it flies to the sector's core),
--                                at most M.BOT_HOLD_CLOSER_TRIES times.
--                                A defend: inside the sector, the nearest hostile ship (M.hunt_find) is hunted with the
--                                hunt's calls (SetSofttarget, the autopilot to it beyond M.BOT_FIGHT_RANGE, nearer
--                                ctx.close_in and the guns); with none in the sector, the ship stays.
--   a station (patrol, wait)     farther than M.BOT_HOLD_RANGE or in another sector: the autopilot to it; nearer: its
--                                own autopilot ends at M.BOT_STATION_RANGE, and the ship stays. Docked: a patrol is
--                                left to the other rules (X4 turns a docked patrol into an undock objective); a wait
--                                stays docked.
--   a person, a ship or nothing  (wait, await) the ship stays where it is: docked stays docked (also a wait or await
--                                at a place while docked).
-- A patrol's hostile target (ctx.fight: hostility or the mission's fight words) and a patrol's ship target are left to
-- the fight and approach rules. A wait or await is given up only for a hostile target (ctx.hostile): a friendly ship
-- waited for in a mission with fight words (story_split's $PrimedDrones, $GetAwayShip) is not shot at.
-- The countdown: MissionObjective2.timeout is UNVERIFIED (the stock UI Lua never reads it; its 'timeout > 0 and
-- ConvertTimeString' is MissionDetails' timeLeft). It counts as a running countdown only when it is positive and has
-- fallen since the last reading; only then does the row say 'left=<minutes>m'. A positive value that does not fall
-- (an absolute time, a constant) shows raw as 'timeout=<value>' so the first live patrol row tells what it holds.
-- Defence (patrol, wait, await, and a defend with nobody to hunt): when the own ship's hull or shield fell since the
-- previous reading (the rule's own reading before; a drop while another rule answered does not count), the nearest
-- hostile ship within
-- M.BOT_HOLD_DEFEND_RANGE (M.hunt_find of native_gate_bot_hunt.lua, read only) becomes the target and the aim assist
-- fires (SetSofttarget, ctx.guns), for M.BOT_HOLD_DEFEND_READINGS readings after the last hit; the ship does not chase.
--
-- Order 98: after the hunt (90, a fight objective with no target, which wants the enemies found) and after the rules
-- of their own that act during their own waits (tutorial_hold 91, barter 92, claim 93, passenger 94: its talks, its
-- ship menu and its wait; the race countdown of plot_race_start at 95; fleet 97: the await of its delivery), before
-- dock_stay (99, the on-foot steps at a dock) and the guidance flight of 'place' (100), so that a hold objective's
-- sector is held instead of flown to again and again, and before 'undock' (200), 'approach' (300) and 'npc' (600),
-- which would leave the area, chase or talk.
-- FOR AUTHORS OF LATER RULES: order 98 answers every wait and await objective that no rule before it took (docked:
-- 'stay docked'). A rule that must act during a wait or await (a barter's transfer talk while docked at
-- gm_barterwares' TargetStation, a passenger's menu at boarding or leaving) needs an order below 98, or must be left
-- out here by its objective text.
--
-- Calls (each a person's call the UI replay captures): ToggleAutoPilot, StartAutoPilot, StopAutoPilot, SetSofttarget,
-- the aim assist's guns and the throttle keys (ctx.guns, ctx.tap, ctx.close_in: the same calls as the hunt rule).
-- Reads: GetActiveObjectiveType (through the objective reader), GetMissionIDObjective2, GetComponentData,
-- GetDistanceBetween, IsAutoPilotActive, GetContainedObjectsByOwner (M.hunt_find).
-- State: ctx.state.hold_mission, ctx.state.hold_areas (one entry per objective type and target of the mission), and the
-- defence and hunt fields hold_hull, hold_shield, hold_hull_reading, hold_hit_readings, hold_defend_target,
-- hold_hunt_target, hold_hunt_follow (reset when the mission changes).
local M=X4LAN_MISSION_BOT

M.BOT_HOLD_RANGE=15000              -- metres from a station: inside its patrol radius (30 or 40 km in GM_Patrol)
M.BOT_HOLD_AGAIN=6                  -- readings outside the area between two guidance asks
M.BOT_HOLD_CLOSER_READINGS=6        -- readings in the sector without a countdown before the guidance is asked again
M.BOT_HOLD_CLOSER_TRIES=2           -- times the guidance is asked again inside the sector
M.BOT_HOLD_HIT_DROP=1               -- percent of hull or shield lost since the last reading: the ship is attacked
M.BOT_HOLD_DEFEND_RANGE=3000        -- metres: an attacker nearer than this is shot back at from where the ship is
M.BOT_HOLD_DEFEND_READINGS=3        -- readings after the last hit while the guns stay on
M.BOT_HOLD_SECONDS_PER_MINUTE=60

-- The objective types the rule holds, and the ones it holds only at a place.
M.BOT_HOLD_TYPES={patrol=true,wait=true,await=true}
M.BOT_HOLD_PLACE_TYPES={defend=true}
-- The objective types that hold the ship where it is (no area to go to).
M.BOT_HOLD_STAY_TYPES={wait=true,await=true}
-- The component data field that names the ship's place of each class of a place target.
M.BOT_HOLD_PLACE_FIELDS={sector='sectorid',zone='zoneid',cluster='clusterid'}

-- The kind of hold objective this is ('patrol', 'wait', 'await', 'defend'), or nil.
function M.hold_type(ctx)
 local objective_type=ctx.objective_type or ''
 if M.BOT_HOLD_TYPES[objective_type] then
  return objective_type
 end
 if M.BOT_HOLD_PLACE_TYPES[objective_type] and ctx.kind=='place' then
  return objective_type
 end
 local words=ctx.words or {}
 if objective_type=='' and words.patrol then
  return 'patrol'
 end
 return nil
end

-- How the rule holds this objective: 'place' (a sector, zone or cluster to stay in), 'station' (a station to stay
-- near), 'stay' (stay where the ship is), or nil when the objective is not one to hold or other rules answer it.
function M.hold_case(ctx)
 if not ctx.has_ship or ctx.kind=='none' then
  return nil
 end
 local hold_type=M.hold_type(ctx)
 if not hold_type then
  return nil
 end
 local stays=M.BOT_HOLD_STAY_TYPES[hold_type]==true
 if ctx.kind=='place' then
  local has_place=tonumber(ctx.target)~=nil and tonumber(ctx.target)~=0
  if has_place and (M.BOT_HOLD_PLACE_FIELDS[ctx.class] or ctx.class=='galaxy') then
   return 'place'
  end
  -- a patrol with no place named: the guidance flight of 'place' answers (it knows where the mission sends the ship)
  return stays and 'stay' or nil
 end
 -- a patrol leaves a target to fight (hostile, or the mission's fight words) to the fight rule; a wait or await only
 -- a hostile one: the friendly ship waited for in a mission with fight words is not to be shot at
 if hold_type=='patrol' and ctx.fight then
  return nil
 end
 if stays and ctx.hostile then
  return nil
 end
 if ctx.class=='station' then
  if hold_type=='patrol' and ctx.is_docked() then
   return nil
  end
  return 'station'
 end
 return stays and 'stay' or nil
end

-- The rule's entry for this objective (one per objective type and target of the mission, kept while the mission is
-- the bot's: a patrol whose target switches from the sector to an enemy ship and back finds its entry again).
function M.hold_area(ctx,hold_type)
 local state=ctx.state
 local mission_id=ctx.mission and ctx.mission.id or '?'
 if state.hold_mission~=mission_id then
  state.hold_mission=mission_id
  state.hold_areas={}
  -- the defence and hunt of the last mission: a hull drop or a target of that mission does not carry over
  state.hold_hull=nil
  state.hold_shield=nil
  state.hold_hull_reading=nil
  state.hold_hit_readings=nil
  state.hold_defend_target=nil
  state.hold_hunt_target=nil
  state.hold_hunt_follow=nil
 end
 local key=hold_type..'|'..tostring(ctx.target_id)
 local area=state.hold_areas[key]
 if not area then
  area={arrived=false,outside=0,inside=0,closer_tries=0,timer_seen=false,timer_running=false,timer_last=nil,
   guided=false}
  state.hold_areas[key]=area
 end
 return area
end

-- The objective's MissionObjective2.timeout as read (UNVERIFIED: seconds left, an absolute time or unused), -1 for
-- none or not positive.
function M.hold_seconds_left(ctx)
 local ok,objective=pcall(ctx.C.GetMissionIDObjective2,ctx.mid)
 if not ok or objective==nil then
  return -1
 end
 local read,timeout=pcall(function()
  return objective.timeout
 end)
 local seconds=read and tonumber(timeout) or nil
 if not seconds or seconds<=0 then
  return -1
 end
 return seconds
end

-- Whether the countdown runs: the value is positive and has fallen since the area's last reading. Once it ran, the
-- area's timer counts as seen (the arrival counted), even while it stands later (enemies near).
function M.hold_timer(area,seconds)
 local last=area.timer_last
 area.timer_running=seconds>0 and last~=nil and last>0 and seconds<last
 area.timer_last=seconds
 if area.timer_running then
  area.timer_seen=true
 end
 return area.timer_running
end

-- The countdown as words for the action text: 'left=<minutes>m' while it runs (in minutes, so the row changes once a
-- minute), 'timeout=<value>' for a positive value that does not fall (raw, to tell what the field holds), else
-- 'no_timer'.
function M.hold_left_words(area,seconds)
 if seconds<=0 then
  return 'no_timer'
 end
 if not area.timer_running then
  return 'timeout='..math.floor(seconds)
 end
 return 'left='..math.ceil(seconds/M.BOT_HOLD_SECONDS_PER_MINUTE)..'m'
end

-- Whether the ship is inside the place target: its sector (zone, cluster) is the target.
function M.hold_inside_place(ctx)
 local field=M.BOT_HOLD_PLACE_FIELDS[ctx.class]
 if not field then
  return true          -- the galaxy: always inside
 end
 local ok,place=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),field)
 if not ok or not place then
  return false
 end
 local converted,digits=pcall(ctx.env.ConvertIDTo64Bit,place)
 if not converted then
  return false
 end
 return ctx.plain(digits)==ctx.target_id
end

-- A percent the own ship reports (hullpercent, shieldpercent), nil when it cannot be read.
local function ship_percent(ctx,field)
 local ok,value=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),field)
 if not ok then
  return nil
 end
 return tonumber(value)
end

-- Whether the ship was hit since the previous reading: its hull or shield fell by M.BOT_HOLD_HIT_DROP percent or more.
-- Compared only with a value this rule read at the reading just before (ctx.readings-1): a drop while another rule
-- answered (a fight, an approach) is not a fresh hit.
function M.hold_was_hit(ctx)
 local state=ctx.state
 local hull=ship_percent(ctx,'hullpercent')
 local shield=ship_percent(ctx,'shieldpercent')
 local readings=tonumber(ctx.readings) or 0
 local previous=state.hold_hull_reading~=nil and state.hold_hull_reading==readings-1
 local hit=false
 if previous and hull and state.hold_hull and state.hold_hull-hull>=M.BOT_HOLD_HIT_DROP then
  hit=true
 end
 if previous and shield and state.hold_shield and state.hold_shield-shield>=M.BOT_HOLD_HIT_DROP then
  hit=true
 end
 state.hold_hull=hull
 state.hold_shield=shield
 state.hold_hull_reading=readings
 return hit
end

-- Shooting back from where the ship is: after a hit, the nearest hostile ship within M.BOT_HOLD_DEFEND_RANGE is the
-- target and the guns fire, for M.BOT_HOLD_DEFEND_READINGS readings after the last hit. Returns the action words, or
-- nil (and the guns off) when there is nothing to shoot back at.
function M.hold_defend(ctx)
 local state=ctx.state
 if M.hold_was_hit(ctx) then
  state.hold_hit_readings=0
 elseif state.hold_hit_readings then
  state.hold_hit_readings=state.hold_hit_readings+1
 end
 local recently_hit=state.hold_hit_readings~=nil and state.hold_hit_readings<M.BOT_HOLD_DEFEND_READINGS
 local attacker=nil
 if recently_hit and M.hunt_find then
  local ok,found=pcall(M.hunt_find,ctx)
  if ok and found and found.distance<=M.BOT_HOLD_DEFEND_RANGE then
   attacker=found
  end
 end
 if not attacker then
  ctx.guns(false)
  return nil
 end
 if state.hold_defend_target~=attacker.digits then
  state.hold_defend_target=attacker.digits
  ctx.C.SetSofttarget(attacker.id,'')
 end
 ctx.guns(true)
 return 'defend '..attacker.digits..' '..math.floor(attacker.distance)..' fire'
end

-- Throttle taps left by a fight's close-in (ctx.close_in) keep the ship moving: one decelerate tap per reading.
local function brake(ctx)
 if not ctx.brake() then
  return nil
 end
 return 'brake taps='..ctx.state.taps
end

-- Ends an autopilot the rule did not ask for (an approach to an earlier target, a chase); its own guidance flight is
-- left to finish. Returns the action words, or nil when there was nothing to end.
local function end_other_autopilot(ctx,area)
 if not ctx.C.IsAutoPilotActive() then
  area.guided=false
  return nil
 end
 if area.guided then
  return 'arriving'
 end
 ctx.env.StopAutoPilot()
 ctx.state.follow=nil
 return 'stop_autopilot'
end

-- Outside a place target: the guidance autopilot, asked again every M.BOT_HOLD_AGAIN readings while it stands. The
-- guidance is Shift+A, a toggle (ToggleAutoPilot): while an autopilot the rule did not ask for flies (a chase that
-- carried the ship out), it would turn that one off instead, so that one ends first and the guidance comes on the
-- next reading.
local function return_to_place(ctx,area)
 area.inside=0
 if ctx.C.IsAutoPilotActive() then
  if area.guided then
   return 'return flying'
  end
  ctx.env.StopAutoPilot()
  ctx.state.follow=nil
  area.outside=0          -- due at the next reading
  return 'return stop_autopilot'
 end
 local due=area.outside%M.BOT_HOLD_AGAIN==0
 area.outside=area.outside+1
 if not due then
  return 'return wait'
 end
 area.guided=true
 ctx.C.ToggleAutoPilot(false)
 return 'return guidance'
end

-- Inside a place target: stay; for a patrol whose countdown has not been seen running, the guidance once more (the
-- sector's core).
local function stay_in_place(ctx,area,hold_type)
 area.arrived=true
 area.outside=0
 area.inside=area.inside+1
 local autopilot=end_other_autopilot(ctx,area)
 if autopilot then
  return autopilot
 end
 local wants_timer=hold_type=='patrol' and not area.timer_seen
 if wants_timer and area.inside>=M.BOT_HOLD_CLOSER_READINGS and area.closer_tries<M.BOT_HOLD_CLOSER_TRIES then
  area.closer_tries=area.closer_tries+1
  area.inside=0
  area.guided=true
  ctx.C.ToggleAutoPilot(false)
  return 'closer guidance try='..area.closer_tries
 end
 return brake(ctx) or 'stay'
end

-- A defend inside its sector: the nearest hostile ship there (M.hunt_find of native_gate_bot_hunt.lua) is hunted with
-- the hunt's own calls: the target once (SetSofttarget), the autopilot to it beyond M.BOT_FIGHT_RANGE, nearer the
-- close-in by the throttle keys and the guns. Returns the action words, or nil with nobody to hunt (the ship stays).
local function hold_hunt(ctx,area)
 local state=ctx.state
 if not M.hunt_find then
  return nil
 end
 local ok,prey=pcall(M.hunt_find,ctx)
 if not ok or not prey then
  state.hold_hunt_follow=nil
  return nil
 end
 area.arrived=true
 area.outside=0
 area.guided=false        -- the chase replaces the guidance flight; once the prey is gone its autopilot ends
 if state.hold_hunt_target~=prey.digits then
  state.hold_hunt_target=prey.digits
  ctx.C.SetSofttarget(prey.id,'')
 end
 local distance=math.floor(prey.distance)
 if prey.distance>M.BOT_FIGHT_RANGE then
  ctx.guns(false)
  local following=state.hold_hunt_follow==prey.digits
  if not ctx.C.IsAutoPilotActive() or not following then
   state.hold_hunt_follow=prey.digits
   ctx.env.StartAutoPilot(prey.lua)
  end
  return 'hunt '..prey.digits..' approach '..distance
 end
 state.hold_hunt_follow=nil
 local closing=ctx.close_in(prey.lua,prey.distance)
 ctx.guns(true)
 return 'hunt '..prey.digits..' '..closing..' fire'
end

-- A station: the autopilot to it while the ship is farther than M.BOT_HOLD_RANGE (or in another sector); nearer, stay.
local function hold_station(ctx,area)
 if ctx.is_docked() then
  return 'stay docked'
 end
 local inside=ctx.same_sector and ctx.distance>=0 and ctx.distance<=M.BOT_HOLD_RANGE
 if not inside then
  area.inside=0
  if not ctx.C.IsAutoPilotActive() or not area.guided then
   area.guided=true
   ctx.env.StartAutoPilot(ctx.target_lua)
   ctx.state.follow=ctx.target_id
   return 'return autopilot'
  end
  return 'return flying'
 end
 area.arrived=true
 area.inside=area.inside+1
 if ctx.C.IsAutoPilotActive() and area.guided and ctx.distance>M.BOT_STATION_RANGE then
  return 'closing'
 end
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  ctx.state.follow=nil
  area.guided=false
  return 'stop_autopilot'
 end
 area.guided=false
 return brake(ctx) or 'stay'
end

-- Stay where the ship is (a wait or await for a person, a ship or nothing): docked stays docked, an autopilot ends.
local function hold_stay(ctx,area)
 if ctx.is_docked() then
  return 'stay docked'
 end
 local autopilot=end_other_autopilot(ctx,area)
 if autopilot then
  return autopilot
 end
 return brake(ctx) or 'stay'
end

-- What the rule does for a place target: hunt (a defend inside), stay docked (a wait or await while docked), stay
-- inside, or return.
local function hold_place(ctx,area,hold_type,docked,inside)
 if docked and M.BOT_HOLD_STAY_TYPES[hold_type] then
  return 'stay docked'
 end
 if inside then
  return stay_in_place(ctx,area,hold_type)
 end
 return return_to_place(ctx,area)
end

M.rule{name='hold',order=98,
 when=function(ctx)
  return M.hold_case(ctx)~=nil
 end,
 act=function(ctx)
  local case=M.hold_case(ctx)
  local hold_type=M.hold_type(ctx)
  local area=M.hold_area(ctx,hold_type)
  local seconds_left=M.hold_seconds_left(ctx)
  M.hold_timer(area,seconds_left)
  local docked=ctx.is_docked()
  local inside=case=='place' and M.hold_inside_place(ctx)
  local hunting=nil
  if inside and hold_type=='defend' and not docked then
   hunting=hold_hunt(ctx,area)
  end
  local defence=nil
  if docked then
   ctx.guns(false)
  elseif not hunting then
   defence=M.hold_defend(ctx)
  end
  local doing
  if hunting then
   doing=hunting
  elseif case=='place' then
   doing=hold_place(ctx,area,hold_type,docked,inside)
  elseif case=='station' then
   doing=hold_station(ctx,area)
  else
   doing=hold_stay(ctx,area)
  end
  local words={'hold',hold_type,doing,M.hold_left_words(area,seconds_left)}
  if defence then
   words[#words+1]=defence
  end
  return table.concat(words,' ')
 end}
