-- The cutscene wait (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 0, before every other
-- rule): while X4 plays a full-screen cutscene (C.IsFullscreenCutsceneActive, the call the stock options menu asks
-- before it opens over the game) a person sits and watches. So does the bot: it answers 'cutscene wait' and makes no
-- call at all, no Escape (it would skip the scene on this client only: the abort chain of e.g. story_boron_prelude's
-- Prelude_Approach_Cutscene_Aborted would run on one client), no keys, no autopilot (the scene's MD stops the player's
-- autopilot and holds the ship with force_player_speed; the guidance flight's 'again' would toggle it back on every
-- M.BOT_GUIDANCE_AGAIN readings), no target, no talk (a talk waiting for its choice would be cancelled after
-- M.BOT_TRY_READINGS readings). The one thing it does is take its fingers off the trigger: the aim assist's guns, if
-- they fire, stop (ctx.guns(false), the bot's known pilot_aim_script call; it lets go, it presses nothing).
-- After the scene, M.BOT_CUTSCENE_AFTER readings still make no input, the last of them the cutscene_ended row (with
-- the default 1, that row is the only one: the MD's fade back and the steps it signals when the scene stops, e.g. the
-- next offer 3 s later, get one reading's time), then the other rules answer again; their own feedback picks up from
-- there (the guidance flight asks the autopilot again, the approach sees it off and starts it).
-- A scene that runs longer than M.BOT_CUTSCENE_LONG readings is still waited out: the row says 'cutscene wait long'.
-- Rows: action=cutscene_wait (once, then every tenth reading), action=cutscene_ended_readings=<n> once at the end.
-- A comm call's talking head or a monitor cutscene is not full screen: the other rules answer as before.
-- Multiplayer: an unowned full-screen cutscene plays on every client (presentation/ui/menus/md_media.h), so every player's bot waits;
-- the read is local UI state, and what it holds back are captured calls only, so no client's world differs by it.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

pcall(ffi.cdef,'bool IsFullscreenCutsceneActive(void);')

M.BOT_CUTSCENE_AFTER=1      -- readings after the scene with no input, the last of them the cutscene_ended row
M.BOT_CUTSCENE_LONG=100     -- readings of one scene after which the row says it is long (it is still waited out)

-- Whether X4 plays a full-screen cutscene now (false when the call cannot be read).
function M.cutscene_active(ctx)
 local ok,active=pcall(function()
  return ctx.C.IsFullscreenCutsceneActive()
 end)
 return ok and active==true
end

M.rule{name='cutscene',order=0,
 when=function(ctx)
  -- a ctx without the bot's state (a bare table of the registry's tests) has seen no scene
  local seen=ctx.state~=nil and ctx.state.cutscene_readings~=nil
  return M.cutscene_active(ctx) or seen
 end,
 act=function(ctx)
  local state=ctx.state
  if M.cutscene_active(ctx) then
   state.cutscene_readings=(state.cutscene_readings or 0)+1
   state.cutscene_after=0
   ctx.guns(false)
   if state.cutscene_readings>M.BOT_CUTSCENE_LONG then
    return 'cutscene wait long'
   end
   return 'cutscene wait'
  end
  state.cutscene_after=(state.cutscene_after or 0)+1
  if state.cutscene_after<M.BOT_CUTSCENE_AFTER then
   return 'cutscene after'
  end
  local readings=state.cutscene_readings
  state.cutscene_readings=nil
  state.cutscene_after=nil
  return 'cutscene ended readings='..readings
 end}
