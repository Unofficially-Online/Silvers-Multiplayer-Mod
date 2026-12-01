-- Plot x4ep1_mentor_subscription (the headquarters plot: Boso Ta's anomaly), a named step of the mission bot
-- (tools/dev/native_gate_mission_bot.lua; the shared pieces in tools/dev/native_gate_bot_plot.lua). Playbook:
-- .local/mission-sweep/playbooks/guild_x4ep1_mentor_subscription.json step 10 (boost_into_anomaly).
--   plot_mentor_anomaly 275  "Fly into: Anomaly" (Phase_TheAnomaly_Find_Anomaly .. Phase_TheAnomaly_End: objective
--                            custom, customaction {30201,1008}, object $OriginAnomaly): the fly-through
--                            (M.plot_fly_through). The flyto and find before it point at a sector with an offset,
--                            which the guidance flight (rule place) already flies. After undock (200), before
--                            approach (300), which would stop 1.5 km short of the wormhole ('near').
-- MP: event_player_entered_anomaly of the plot's owner; the plot needs its claim for player 2 (mp_plot_claim).
local M=X4LAN_MISSION_BOT

M.PLOT_MENTOR_FLY_INTO={30201,1008}    -- the custom action "Fly into" of the anomaly objective

M.rule{name='plot_mentor_anomaly',order=275,
 when=function(ctx)
  if ctx.kind~='object' or not ctx.plot_anomaly then
   return false
  end
  return M.plot_action_is(ctx,M.PLOT_MENTOR_FLY_INTO[1],M.PLOT_MENTOR_FLY_INTO[2])
 end,
 act=function(ctx)
  return M.plot_fly_through(ctx,'anomaly fly_into')
 end}
