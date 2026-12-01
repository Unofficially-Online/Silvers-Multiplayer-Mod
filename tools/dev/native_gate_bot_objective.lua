-- The objective reader (a reader of the mission bot, tools/dev/native_gate_mission_bot.lua; order 10): what the
-- mission's current step asks, read the way the HUD and the mission list read it, so that rules can key on the
-- objective's kind and not only on the mission's type words (playbooks of 23 Nov: talk-to, dock, deploy, scan, destroy,
-- protect, fly-to and collect steps inside missions whose type words say something else).
--   ctx.objective_type         X4's active objective type (GetActiveObjectiveType: the player's active mission, which
--                              the bot makes its mission), e.g. 'flyto', 'destroy', 'talkto'; '' when X4 names none
--   ctx.objective_step         the briefing step that is active (GetMissionIDDetails activeBriefingStep), 0 for none
--   ctx.objective_steps        how many briefing steps the mission has
--   ctx.objective_action_text  the active step's action text (GetMissionObjectiveStep3 actiontext), '' for none
-- Its words in the bot's row: objtype=<type> step=<n>/<steps>. Read only, the client's own mission list.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'typedef struct { const char* text; const char* actiontext; const char* detailtext; int step; bool failed; bool completedoutofsequence; } MissionObjectiveStep3;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'MissionObjectiveStep3 GetMissionObjectiveStep3(uint64_t missionid, size_t objectiveIndex);',
  'const char* GetActiveObjectiveType(void);'}) do
 pcall(ffi.cdef,line)
end

local function text_of(pointer)
 return pointer~=nil and ffi.string(pointer) or ''
end

M.reader{name='objective',order=10,read=function(ctx)
 local C=ctx.C
 ctx.objective_type=''
 ctx.objective_step=0
 ctx.objective_steps=0
 ctx.objective_action_text=''
 if not M.reading(ctx) then
  return
 end
 local ok,kind=pcall(C.GetActiveObjectiveType)
 if ok then
  ctx.objective_type=text_of(kind)
 end
 local ok2,details=pcall(C.GetMissionIDDetails,ctx.mid)
 if ok2 and details~=nil then
  ctx.objective_step=tonumber(details.activeBriefingStep) or 0
  ctx.objective_steps=tonumber(details.numBriefingObjectives) or 0
  if ctx.objective_step>0 then
   local ok3,step=pcall(C.GetMissionObjectiveStep3,ctx.mid,ctx.objective_step)
   if ok3 and step~=nil then
    ctx.objective_action_text=text_of(step.actiontext)
   end
  end
 end
 ctx.row_extra[#ctx.row_extra+1]='objtype='..(ctx.objective_type~='' and ctx.objective_type or '-')
 ctx.row_extra[#ctx.row_extra+1]='step='..ctx.objective_step..'/'..ctx.objective_steps
end}
