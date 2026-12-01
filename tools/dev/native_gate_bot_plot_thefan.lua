-- Plot story_thefan (Tides of Avarice: the Fan), named steps of the mission bot (tools/dev/native_gate_mission_bot.lua;
-- the shared pieces in tools/dev/native_gate_bot_plot.lua). Playbook:
-- .local/mission-sweep/playbooks/plot_story_thefan.json.
--   plot_thefan_finish 270  Ch7, the rigged race: the finish line ($FinishLine, triggerobject_race_finish_01_macro) is
--                           the target (customaction {30251,7143} / {30251,7144}): the fly-through. When the radar
--                           scrambler brings "Teleport to: <second ship>" ({30251,7137}), the bot cannot teleport (X4's
--                           TeleportPlayerTo is no call the UI replay captures: the UI guard refuses it), so it
--                           flies the race ship on through the finish line it saw last:
--                           Ch7_5_Race_FinishLineTrigger_v2 accepts the race ship as well as the second one ("so
--                           also continue if player raced in his 1 ship").
--   plot_thefan_tide   275  Ch9, through the Tide anomaly S2B_anomaly_01 (objective custom on $AnomaliesS2toS3): its
--                           action says whether it is open. {30251,9134} "wait for the next Tide" and {30251,9135}
--                           "prepare" (closed): the ship waits M.PLOT_TIDE_HOLD from the anomaly, still (the autopilot
--                           to it, then the brake); {30251,9136} "fly through" (open for 2 minutes, 10 s after the
--                           Tide's damage): the fly-through. Nothing forces the Tide: that would be a world cheat
--                           (an MD signal of md.Setup_DLC_Pirate.RequestPhase_Wave), which the bot does not raise.
-- Both: after undock (200) and before approach (300), which would stop 1.5 km short ('near') of a target the plot
-- wants flown through.
-- MP: the race and the Tide window are the plot's owner's (Ch2's accept claims every later chapter for that slot);
-- the Tide itself is world state every client shares.
local M=X4LAN_MISSION_BOT

M.PLOT_THEFAN_TELEPORT={30251,7137}     -- "Teleport to:" (Ch7_5_Teleport)
M.PLOT_THEFAN_TIDE_WAIT={30251,9134}    -- the anomaly is closed: wait for the next Tide
M.PLOT_THEFAN_TIDE_PREPARE={30251,9135} -- the Tide is coming: the anomaly opens after it
M.PLOT_THEFAN_TIDE_OPEN={30251,9136}    -- the anomaly is open: fly through it
M.PLOT_TIDE_HOLD=5000                   -- metres from the closed anomaly the ship waits at

-- ---------------------------------------------------------------------------------------------------------------------
-- Ch7: the finish line.

-- The finish line this mission showed last, while it is still in the game (its sector reads).
local function remembered_finish(ctx)
 local finish=ctx.state and ctx.state.plot_thefan_finish
 if finish==nil or ctx.mission==nil or finish.mission~=ctx.mission.id then
  return nil
 end
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(finish.digits),'sectorid')
 if not ok or sector==nil then
  return nil
 end
 return finish
end

local function teleport_asked(ctx)
 return M.plot_action_is(ctx,M.PLOT_THEFAN_TELEPORT[1],M.PLOT_THEFAN_TELEPORT[2])
end

M.rule{name='plot_thefan_finish',order=270,
 when=function(ctx)
  if ctx.kind~='object' then
   return false
  end
  if ctx.plot_finish then
   return true
  end
  return teleport_asked(ctx) and remembered_finish(ctx)~=nil
 end,
 act=function(ctx)
  if ctx.plot_finish then
   ctx.state.plot_thefan_finish={mission=ctx.mission.id,digits=ctx.target_id}
   return M.plot_fly_through(ctx,'race finish')
  end
  local finish=remembered_finish(ctx)
  local target=M.plot_object(ctx,finish.digits)
  return M.plot_fly_through(ctx,'race finish no_teleport',target)
 end}

-- ---------------------------------------------------------------------------------------------------------------------
-- Ch9: the Tide window.

-- 'open', 'wait', 'prepare' or nil: what the anomaly objective's action says.
local function tide_phase(ctx)
 if M.plot_action_is(ctx,M.PLOT_THEFAN_TIDE_OPEN[1],M.PLOT_THEFAN_TIDE_OPEN[2]) then
  return 'open'
 end
 if M.plot_action_is(ctx,M.PLOT_THEFAN_TIDE_WAIT[1],M.PLOT_THEFAN_TIDE_WAIT[2]) then
  return 'wait'
 end
 if M.plot_action_is(ctx,M.PLOT_THEFAN_TIDE_PREPARE[1],M.PLOT_THEFAN_TIDE_PREPARE[2]) then
  return 'prepare'
 end
 return nil
end

-- The anomaly is closed: the autopilot to it until M.PLOT_TIDE_HOLD, then the brake, then stillness.
local function tide_hold(ctx,phase)
 local label='tide '..phase
 local far=not ctx.same_sector or ctx.distance<0 or ctx.distance>M.PLOT_TIDE_HOLD
 if far then
  if not ctx.C.IsAutoPilotActive() or ctx.state.plot_thefan_hold~=ctx.target_id then
   ctx.env.StartAutoPilot(ctx.target_lua)
   ctx.state.plot_thefan_hold=ctx.target_id
  end
  return label..' approach'
 end
 if ctx.state.plot_thefan_hold~=nil then
  ctx.state.plot_thefan_hold=nil
  M.plot_brake(ctx)
  return label..' brake'
 end
 return label..' holding'
end

M.rule{name='plot_thefan_tide',order=275,
 when=function(ctx)
  if ctx.kind~='object' or not ctx.plot_anomaly then
   return false
  end
  return tide_phase(ctx)~=nil
 end,
 act=function(ctx)
  ctx.guns(false)
  local phase=tide_phase(ctx)
  if phase=='open' then
   ctx.state.plot_thefan_hold=nil
   return M.plot_fly_through(ctx,'tide open')
  end
  return tide_hold(ctx,phase)
 end}
