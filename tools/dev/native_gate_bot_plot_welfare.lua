-- Plot story_research_welfare_1 (Boso Ta's gambling hall research: Drek's time trial and the man-made anomalies),
-- named steps of the mission bot (tools/dev/native_gate_mission_bot.lua; the shared pieces in
-- tools/dev/native_gate_bot_plot.lua). Playbook: .local/mission-sweep/playbooks/plot_story_research_welfare_1.json.
--   plot_race_start    95  the time trial's start (md RML_Race_Timetrial FlyToStart, steps 6-7 of the playbook): the
--                         objectives hold_position (the ship moves faster than 2 m/s), lookat (ring 1 must be within
--                         10 degrees of the nose) and the countdown's wait. A person stops, turns to the first ring
--                         and holds still for 3 s; the bot stops (autopilot off, the stop key), turns by a short burst
--                         of the guidance autopilot (Shift+A: the look-at objective's guidance is the first ring) and
--                         brakes again, and holds still through the countdown. Before place (100): these objectives
--                         point at a sector, where the guidance flight would move the ship again and break the checks.
--                         hold_position and lookat are set only by this RML (and hold_position by two Timelines
--                         spacesuit scenarios, where stopping is also the answer).
--                         Feedback: M.PLOT_RACE_TURNS turns that bring no countdown switch to the other burst length.
--   plot_race_ring    270  a ring of the time trial is the objective's target (flyto $Target): the fly-through
--                         (M.plot_fly_through): the autopilot far, the flight keys through the ring near. After undock
--                         (200), before approach (300), which stops 1.5 km short ('near').
--   plot_welfare_anomaly 275  the plot's anomaly mission (a new mission of the same name, {30222,1701}) points at an
--                         anomaly: find Drek through $Anomaly_1, and the three traversals that destabilise the pair
--                         (objective custom {30222,1786}). A person flies into the wormhole; so does the bot (the
--                         fly-through). Before approach (300) for the same reason.
-- The time trial (rml_race_timetrial.xml) is also run by the Timelines race scenarios; its objectives and rings are
-- the RML's own, so these rules serve those as well.
-- MP: the time trial checks player.controlled and the race ship of the plot's owner; the anomaly cues listen for
-- event_player_entered_anomaly. Both inherit the plot's claim (mp_plot_claim): unclaimed, player 2's flight counts
-- for nobody. The flight itself is the player's own keys and autopilot, replayed in the player's scope.
local M=X4LAN_MISSION_BOT

M.PLOT_WELFARE_MISSION={30222,1701}      -- the plot's mission name (Intro_TalkTo and The_Anomalies_Fly_To)
M.PLOT_WELFARE_TRAVERSE={30222,1786}     -- the custom action "traverse" of The_Anomalies_Boso_Conv_End
-- The start objectives only the time trial sets (rml_race_timetrial.xml FlyToStart).
M.PLOT_RACE_START_OBJECTIVES={hold_position=true,lookat=true}
M.PLOT_RACE_TURN_READINGS={1,2}          -- readings the autopilot turns the ship before the brake: first way, next way
M.PLOT_RACE_TURNS=3                      -- turns of one burst length without the countdown before the other length

-- ---------------------------------------------------------------------------------------------------------------------
-- The time trial's start.

local function race_state(ctx)
 local race=ctx.state.plot_race
 if race==nil or race.mission~=ctx.mission.id then
  race={mission=ctx.mission.id,turning=false,turned_at=0,turns=0,way=1,hold_readings=0}
  ctx.state.plot_race=race
 end
 return race
end

-- hold_position: the ship is faster than 2 m/s at the start. The stop key, again every M.BOT_TRY_READINGS readings
-- while the objective stays.
local function race_hold(ctx,race)
 race.turning=false
 local press=race.hold_readings%M.BOT_TRY_READINGS==0
 race.hold_readings=race.hold_readings+1
 if not press then
  return 'race hold braking'
 end
 M.plot_brake(ctx)
 return 'race hold brake'
end

-- The countdown (3 s, no input): the ship stays still. A countdown also says the last turn worked.
local function race_countdown(ctx,race)
 race.turning=false
 race.turns=0
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
 end
 return 'race countdown'
end

-- lookat: a burst of the guidance autopilot turns the nose to the first ring, the brake ends it.
local function race_look(ctx,race)
 local burst=M.PLOT_RACE_TURN_READINGS[race.way]
 if race.turning then
  if ctx.readings-race.turned_at<burst then
   return 'race look turning way='..race.way
  end
  race.turning=false
  M.plot_brake(ctx)
  return 'race look brake way='..race.way
 end
 race.turns=race.turns+1
 if race.turns>M.PLOT_RACE_TURNS then
  race.way=race.way%#M.PLOT_RACE_TURN_READINGS+1
  race.turns=1
 end
 if not ctx.C.IsAutoPilotActive() then
  ctx.C.ToggleAutoPilot(false)
 end
 race.turning=true
 race.turned_at=ctx.readings
 return 'race look turn='..race.turns..' way='..race.way
end

M.rule{name='plot_race_start',order=95,
 when=function(ctx)
  if not ctx.has_ship or ctx.kind~='place' then
   return false
  end
  if M.PLOT_RACE_START_OBJECTIVES[ctx.objective_type] then
   return true
  end
  -- the countdown's wait belongs to the race only right after this mission's start checks
  local race=ctx.state and ctx.state.plot_race
  return ctx.objective_type=='wait' and race~=nil and ctx.mission~=nil and race.mission==ctx.mission.id
 end,
 act=function(ctx)
  ctx.guns(false)
  local race=race_state(ctx)
  if ctx.objective_type=='hold_position' then
   return race_hold(ctx,race)
  end
  race.hold_readings=0
  if ctx.objective_type=='wait' then
   return race_countdown(ctx,race)
  end
  return race_look(ctx,race)
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The rings.

M.rule{name='plot_race_ring',order=270,
 when=function(ctx)
  return ctx.kind=='object' and ctx.plot_ring==true
 end,
 act=function(ctx)
  ctx.state.plot_race=nil      -- the race is on: a later wait of this mission is no countdown
  return M.plot_fly_through(ctx,'race ring')
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The anomalies.

local function welfare_anomaly_label(ctx)
 if M.plot_action_is(ctx,M.PLOT_WELFARE_TRAVERSE[1],M.PLOT_WELFARE_TRAVERSE[2]) then
  return 'anomaly traverse'
 end
 if ctx.objective_type=='find' then
  return 'anomaly find_drek'
 end
 return 'anomaly enter'
end

M.rule{name='plot_welfare_anomaly',order=275,
 when=function(ctx)
  if ctx.kind~='object' or not ctx.plot_anomaly then
   return false
  end
  return M.plot_mission_is(ctx,M.PLOT_WELFARE_MISSION[1],M.PLOT_WELFARE_MISSION[2])
 end,
 act=function(ctx)
  return M.plot_fly_through(ctx,welfare_anomaly_label(ctx))
 end}
