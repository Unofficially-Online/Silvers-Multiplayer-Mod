-- The thread driver (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 48: after the talk driver
-- at 45, before the suit at 50, the hunt at 90, the guidance flight at 100 and every rule that plays an objective,
-- which it asks itself on the submission's reading): a mission thread (a guild or war thread of md.MC_Management, a plot chain such as
-- story_yaki's) is listed by GetNumMissions as the thread itself plus its submissions. The bot plays the first new
-- entry, which may be the thread (no objective of its own: the guidance flight flew in circles) or a submission that
-- waits for its turn (no objective yet). A person opens the thread in the map, sees its submissions and sets the one
-- that is under way active; so does this rule:
--   1. The thread: the mission itself when it is one (GetMissionDetails' thread type, or submissions listed under it),
--      or the thread of a submission without an objective (GetMissionDetails' threadmissionid).
--   2. Its submissions, as the map reads them (GetMissionThreadSubMissions; a submission that is itself a thread is
--      opened in turn). When the FFI lists none, the mission list's entries whose threadmissionid is the thread.
--   3. The pick: only a submission that has an objective is ever played or set active: the one X4 has active
--      (GetActiveMissionID: X4 activates the next itself, remove_mission activate="next"), else the one picked
--      before, else the first in the list (M.thread_pick). One not active yet is set active (SetActiveMission, the
--      map's "Set active" button, captured by the missions family). No submission with an objective (between two
--      sequential submissions, a plot thread waiting for a talk or a cutscene): the bot settles and waits
--      ('wait sub=<S> no_objective'); it flies no guidance and shoots nothing.
--   4. Feedback: a submission X4 does not make active within M.BOT_TRY_READINGS readings is passed over for another
--      one with an objective (none: it is played on as it is). The stall rotation of a parallel thread is the
--      exception: only a thread named in M.BOT_THREAD_ROTATE (by its digits or its name) is rotated, so a parallel
--      thread of alternatives (story_yaki's Ch22_Decide_Outcome: the endings A/B/C) never is. There, a submission
--      whose progress, objective and target stay the same for M.BOT_THREAD_STALL readings while the bot has arrived
--      and waits (no autopilot, near its target or at its guidance) makes room for another one with an objective;
--      a reading in flight is a change.
--   5. Play: the picked submission's own reading (its types, objective, progress, wares and target, the target's
--      reading by the module's own M.wanted_wares and M.read_object), the readers once more on it, then the first other
--      rule whose when holds acts on it. The row's action names what was done: thread=<thread> sub=<submission>
--      rule=<rule> <the submission's progress and target> <the action>.
-- The bot's per-mission fields (what was given, stocked, tried, sold, talked to ...) are kept per played mission id:
-- a switch to another submission keeps the last one's fields and brings the new one's (fresh the first time), so the
-- third deploy submission starts with satellites again and a second hand-in gives its wares again. The reader
-- thread_state does the same when the bot's own mission is another one than the one the rule played last (a
-- submission that became the newest entry itself, a new mission after the thread).
-- Reads only, but for SetActiveMission (captured and replayed in this player's scope) and the rule it hands over to.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_THREAD_STALL=60       -- readings arrived without any change before a rotated thread's next submission is tried
-- Parallel threads whose submissions are all to be done, by the thread's digits or name (true: rotated on a stall).
-- Empty by default: a parallel thread may hold alternatives (an ending to choose), which must never be switched.
M.BOT_THREAD_ROTATE=M.BOT_THREAD_ROTATE or {}
M.BOT_THREAD_DEPTH=3        -- submissions that are threads themselves are opened this deep
M.BOT_THREAD_MAX_SUBS=32    -- submissions read of one thread at most
-- The bot's fields that belong to the mission it plays, and what they are for a mission not played before.
M.BOT_THREAD_FIELDS={
 given=function() return {} end,
 stocked=function() return false end,
 tried=function() return 0 end,
 try_progress=function() return nil end,
 try_readings=function() return 0 end,
 launched=function() return nil end,
 working=function() return nil end,
 guidance_at=function() return nil end,
 guidance_progress=function() return nil end,
 sold=function() return {} end,
 talked=function() return {} end,
 talk_npc=function() return nil end,
 talk_wait=function() return 0 end,
 target=function() return nil end,
 follow=function() return nil end,
}
-- GetMissionDetails(i)'s answers by place (as menu_map's getMissionInfoHelper names them).
local DETAIL_THREAD_TYPE=5
local DETAIL_MAIN_TYPE=6
local DETAIL_SUB_TYPE=7
local DETAIL_HAS_OBJECTIVE=23
local DETAIL_THREAD_ID=24

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef uint64_t MissionID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'uint32_t GetNumMissionThreadSubMissions(MissionID missionid);',
  'uint32_t GetMissionThreadSubMissions(MissionID* result, uint32_t resultlen, MissionID missionid);',
  'uint64_t GetActiveMissionID(void);'}) do
 pcall(ffi.cdef,line)
end

local function text_of(pointer)
 if pointer==nil then
  return ''
 end
 if type(pointer)=='string' then
  return pointer
 end
 local ok,text=pcall(ffi.string,pointer)
 return ok and text or ''
end

-- A mission ID's digits, '0' for none (nil, 0, a NULL cdata).
local function digits_of(ctx,id)
 if id==nil then
  return '0'
 end
 return ctx.plain(id)
end

-- GetMissionIDDetails for a mission (its digits), or nil when X4 does not answer.
function M.thread_details(ctx,mission)
 local ok,details=pcall(ctx.C.GetMissionIDDetails,ctx.u64(mission))
 if ok and details~=nil then
  return details
 end
 return nil
end

-- The mission list's row of a mission (its digits): GetMissionDetails(i)'s answers, or nil.
function M.thread_list_row(ctx,mission)
 local ok,count=pcall(ctx.env.GetNumMissions)
 for i=1,ok and tonumber(count) or 0 do
  local row={ctx.env.GetMissionDetails(i)}
  if digits_of(ctx,row[1])==mission then
   return row
  end
 end
 return nil
end

-- The submissions of a thread (its digits) as the map lists them, else the list's entries that name it as theirs.
function M.thread_submissions(ctx,thread)
 local out={}
 local ok,count=pcall(ctx.C.GetNumMissionThreadSubMissions,ctx.u64(thread))
 count=ok and math.min(tonumber(count) or 0,M.BOT_THREAD_MAX_SUBS) or 0
 if count>0 then
  local buffer=ffi.new('MissionID[?]',count)
  local read_ok,found=pcall(ctx.C.GetMissionThreadSubMissions,buffer,count,ctx.u64(thread))
  for i=0,(read_ok and math.min(tonumber(found) or 0,count) or 0)-1 do
   out[#out+1]=digits_of(ctx,buffer[i])
  end
 end
 if #out>0 then
  return out
 end
 local list_ok,missions=pcall(ctx.env.GetNumMissions)
 for i=1,list_ok and tonumber(missions) or 0 do
  local row={ctx.env.GetMissionDetails(i)}
  if digits_of(ctx,row[DETAIL_THREAD_ID])==thread then
   out[#out+1]=digits_of(ctx,row[1])
  end
 end
 return out
end

-- Whether a mission (its digits, its list row if known) is a thread: a thread type, or submissions under it.
function M.thread_is_thread(ctx,mission,row)
 local thread_type=row and row[DETAIL_THREAD_TYPE]
 if type(thread_type)=='string' and thread_type~='' then
  return true
 end
 local details=M.thread_details(ctx,mission)
 if details and text_of(details.threadType)~='' then
  return true
 end
 local ok,count=pcall(ctx.C.GetNumMissionThreadSubMissions,ctx.u64(mission))
 return ok and (tonumber(count) or 0)>0
end

-- Whether a mission (its digits, its list row) has an objective of its own: X4's hasObjective, else a text or target.
function M.thread_has_objective(ctx,mission,row)
 local details=M.thread_details(ctx,mission)
 if details and details.hasObjective~=nil then
  return details.hasObjective==true
 end
 if row and row[DETAIL_HAS_OBJECTIVE]~=nil then
  return row[DETAIL_HAS_OBJECTIVE]==true
 end
 local ok,objective=pcall(ctx.C.GetMissionIDObjective2,ctx.u64(mission))
 return ok and text_of(objective.objectiveText)~=''
end

-- The thread the bot's mission belongs to: the mission when it is a thread, the thread of a submission that has no
-- objective yet; nil for anything else (a submission under way, an ordinary mission: the other rules play it).
function M.thread_of(ctx)
 local mission=ctx.mission.id
 local row=ctx.details
 if M.thread_is_thread(ctx,mission,row) then
  return mission
 end
 local thread=digits_of(ctx,row and row[DETAIL_THREAD_ID])
 if thread=='0' then
  local details=M.thread_details(ctx,mission)
  thread=details and digits_of(ctx,details.threadMissionID) or '0'
 end
 if thread=='0' or M.thread_has_objective(ctx,mission,row) then
  return nil
 end
 return thread
end

-- The playable submissions of a thread, depth first (a submission that is a thread gives its own).
function M.thread_leaves(ctx,thread,depth,out)
 out=out or {}
 for _,submission in ipairs(M.thread_submissions(ctx,thread)) do
  if depth<M.BOT_THREAD_DEPTH and M.thread_is_thread(ctx,submission,nil) then
   M.thread_leaves(ctx,submission,depth+1,out)
  else
   out[#out+1]=submission
  end
 end
 return out
end

-- The first submission that has an objective and is not passed over: X4's active one, the one picked before, the
-- first in the list; nil for none.
local function first_ready(ctx,submissions,active)
 local state=ctx.state
 local listed={}
 for _,submission in ipairs(submissions) do
  listed[submission]=true
 end
 local function ready(submission)
  if submission==nil or not listed[submission] or state.thread_passed[submission] then
   return false
  end
  return M.thread_has_objective(ctx,submission,nil)
 end
 if ready(active) then
  return active
 end
 if ready(state.thread_pick) then
  return state.thread_pick
 end
 for _,submission in ipairs(submissions) do
  if ready(submission) then
   return submission
  end
 end
 return nil
end

-- The submission to play: only one with an objective (first_ready). A waiting submission X4 holds active (the bot's
-- own first SetActiveMission, made on the list's first new entry) does not keep the bot from the one under way. All
-- with an objective passed over: a new round over them. None has an objective: nil (the bot waits).
function M.thread_pick(ctx,submissions,active)
 local pick=first_ready(ctx,submissions,active)
 if pick then
  return pick
 end
 local passed_any=next(ctx.state.thread_passed)~=nil
 if not passed_any then
  return nil
 end
 ctx.state.thread_passed={}
 return first_ready(ctx,submissions,active)
end

-- Whether another submission than the pick has an objective and is not passed over (one to make room for).
function M.thread_other_ready(ctx,submissions,pick)
 for _,other in ipairs(submissions) do
  if other~=pick and not ctx.state.thread_passed[other] and M.thread_has_objective(ctx,other,nil) then
   return true
  end
 end
 return false
end

-- The bot's per-mission fields: the ones of the mission played so far are kept, the new one's brought back.
function M.thread_switch_state(ctx,mission)
 local state=ctx.state
 state.thread_kept=state.thread_kept or {}
 local playing=state.thread_playing or ctx.mission.id
 if playing==mission then
  state.thread_playing=mission
  return
 end
 local kept={}
 for field in pairs(M.BOT_THREAD_FIELDS) do
  kept[field]=state[field]
 end
 state.thread_kept[playing]=kept
 local back=state.thread_kept[mission]
 for field,fresh in pairs(M.BOT_THREAD_FIELDS) do
  if back then
   state[field]=back[field]
  else
   state[field]=fresh()
  end
 end
 state.thread_playing=mission
end

-- The reading of a submission: a ctx that is the bot's ctx with the submission's mission fields in place.
function M.thread_context(ctx,mission)
 local C=ctx.C
 local sub=setmetatable({},{__index=ctx})
 local mid=ctx.u64(mission)
 local mission_lua=ctx.lua_id(mission)
 local row=M.thread_list_row(ctx,mission) or {}
 local details=M.thread_details(ctx,mission)
 local maintype=row[DETAIL_MAIN_TYPE]
 local subtype=row[DETAIL_SUB_TYPE]
 if maintype==nil and details then
  maintype=text_of(details.mainType)
  subtype=text_of(details.subType)
 end
 local name=row[2] or (details and text_of(details.missionName)) or ''
 local objective=C.GetMissionIDObjective2(mid)
 local current=tonumber(objective.curProgress) or 0
 local maximum=tonumber(objective.maxProgress) or 0
 local num_targets=tonumber(objective.numTargets) or 0
 local target=C.GetMissionIDObjectiveTarget(mid,1)
 if tonumber(target)==0 and num_targets>1 then
  target=C.GetMissionIDObjectiveTarget(mid,2)
 end
 sub.mission={id=mission,raw=mission,name=tostring(name)}
 sub.mid=mid
 sub.mission_lua=mission_lua
 sub.details=row
 sub.maintype=tostring(maintype)
 sub.subtype=tostring(subtype)
 sub.words=M.type_words(sub.maintype,sub.subtype)
 sub.text=text_of(objective.objectiveText)
 sub.current=current
 sub.maximum=maximum
 sub.progress=current..'/'..maximum
 sub.num_targets=num_targets
 sub.wares=M.wanted_wares(C,ctx.env,mid,mission_lua,maximum-current)
 sub.given=nil
 sub.give_skip=false
 sub.target=target
 sub.target_id=ctx.plain(target)
 sub.class=tonumber(target)~=0 and ctx.class_of(target) or 'none'
 sub.row_extra={}
 -- the target object's fields, set for every kind so that none falls through to the thread's own reading
 sub.target_lua=false
 sub.lookup_ok=false
 sub.same_sector=false
 sub.distance=-1
 sub.hostile=false
 sub.fight=false
 sub.follow=false
 sub.dock_wanted=false
 sub.range=M.BOT_NEAR_RANGE
 sub.near=false
 sub.docked_here=false
 -- the bot's settle keeps an escort's autopilot by the bot's own ctx; here by the submission's
 sub.settle=function()
  if C.IsAutoPilotActive() and not sub.follow then
   ctx.env.StopAutoPilot()
   ctx.state.follow=nil
  end
  ctx.guns(false)
 end
 if sub.has_ship and (sub.class=='none' or M.BOT_PLACE_CLASSES[sub.class]) then
  sub.kind='place'
 elseif sub.has_ship then
  sub.kind='object'
  sub.target_lua=ctx.lua_id(target)
  M.read_object(sub)
 else
  sub.kind='none'
 end
 return sub
end

-- Whether the bot, after the rule's act, has arrived and waits: no autopilot, no docking flight, and near the target
-- object or at the guidance's place (fly_guidance counts the readings there in guidance_at).
function M.thread_arrived(sub)
 if sub.C.IsAutoPilotActive() or sub.state.docker then
  return false
 end
 if sub.kind=='object' then
  return sub.near==true
 end
 if sub.kind=='place' then
  return (sub.state.guidance_at or 0)>0
 end
 return false
end

-- The first rule other than this one that answers for the submission: the row's words (the rule's name, the
-- submission's progress and target, its action) and whether the bot has arrived and waits after it.
function M.thread_play(sub)
 local failed=M.read_all(sub)
 local given=nil
 if sub.give_skip~=true and #sub.wares>0 and M.any(sub.words,M.BOT_HANDIN_WORDS) then
  given=sub.give(sub.wares)
 end
 sub.given=given
 local chosen=nil
 for _,rule in ipairs(M.ordered()) do
  if rule.name~='thread' and rule.when(sub) then
   chosen=rule
   break
  end
 end
 local action=chosen and chosen.act(sub) or 'wait'
 local parts={'rule='..(chosen and chosen.name or 'none'),'progress='..sub.progress,'target='..sub.target_id..'/'..sub.class}
 -- words that change at every reading (the module's M.BOT_ROW_VOLATILE: speed, place ...) are in the bot's own row
 -- already; in the action they would write a row at every reading
 local volatile=M.BOT_ROW_VOLATILE or {}
 for _,extra in ipairs(sub.row_extra) do
  local name=extra:match('^([%w_]+)=')
  if not (name and volatile[name]) then
   parts[#parts+1]=extra
  end
 end
 if #failed>0 then
  parts[#parts+1]='reader_error='..table.concat(failed,',')
 end
 parts[#parts+1]=action
 if given then
  parts[#parts+1]=given
 end
 return table.concat(parts,' '),M.thread_arrived(sub)
end

-- Forgets the pick so that the next reading picks again.
local function pass_over(state,pick)
 state.thread_passed[pick]=true
 state.thread_pick=nil
 state.thread_asked=nil
 state.thread_still=0
 state.thread_still_key=nil
end

-- Feedback before the play: asked active and not made active by X4 within M.BOT_TRY_READINGS readings, the pick is
-- passed over when another submission has an objective (else it is played on as it is). The pass's words, or nil.
function M.thread_feedback(ctx,thread,pick,active,submissions)
 local state=ctx.state
 if pick==active then
  state.thread_waited=0
  return nil
 end
 state.thread_waited=(state.thread_waited or 0)+1
 if state.thread_waited<M.BOT_TRY_READINGS or not M.thread_other_ready(ctx,submissions,pick) then
  return nil
 end
 pass_over(state,pick)
 return 'thread='..thread..' pass sub='..pick..' not_active'
end

-- Whether a thread is one whose submissions are rotated on a stall: parallel, and named in M.BOT_THREAD_ROTATE.
function M.thread_rotates(ctx,thread)
 local details=M.thread_details(ctx,thread)
 local row=M.thread_list_row(ctx,thread)
 local kind=(row and row[DETAIL_THREAD_TYPE]) or (details and text_of(details.threadType)) or ''
 if kind~='parallel' then
  return false
 end
 local name=(row and row[2]) or (details and text_of(details.missionName)) or ''
 return M.BOT_THREAD_ROTATE[thread]==true or M.BOT_THREAD_ROTATE[tostring(name)]==true
end

-- Feedback after the play, for a rotated thread only: the pick standing still (progress, objective and target the
-- same) for M.BOT_THREAD_STALL readings while the bot has arrived and waits makes room for another submission with an
-- objective. A reading in flight or docking is a change. The pass's words, or nil.
function M.thread_stall(ctx,thread,pick,sub,arrived,submissions)
 local state=ctx.state
 if not arrived then
  state.thread_still_key=nil
  state.thread_still=0
  return nil
 end
 local key=pick..'|'..sub.progress..'|'..sub.text..'|'..sub.target_id
 if state.thread_still_key~=key then
  state.thread_still_key=key
  state.thread_still=0
  return nil
 end
 state.thread_still=state.thread_still+1
 if state.thread_still<M.BOT_THREAD_STALL or not M.thread_rotates(ctx,thread) then
  return nil
 end
 if not M.thread_other_ready(ctx,submissions,pick) then
  return nil
 end
 pass_over(state,pick)
 return 'thread='..thread..' pass sub='..pick..' still'
end

-- No submission with an objective: the bot settles (the autopilot ends, the guns stop) and waits for the thread's
-- next step. The row names the submission X4 holds active, else the first.
local function wait_for_objective(ctx,thread,submissions,active)
 ctx.settle()
 local shown=submissions[1]
 for _,submission in ipairs(submissions) do
  if submission==active then
   shown=active
  end
 end
 return 'thread='..thread..' wait sub='..shown..' no_objective'
end

M.rule{name='thread',order=48,
 when=function(ctx)
  if not ctx.mission then
   return false
  end
  -- on the reading's ctx, not in the bot's state: when only reads
  ctx.thread_now=M.thread_of(ctx)
  return ctx.thread_now~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local thread=ctx.thread_now or M.thread_of(ctx)
  state.thread_passed=state.thread_passed or {}
  state.thread_kept=state.thread_kept or {}
  local submissions=M.thread_leaves(ctx,thread,1)
  if #submissions==0 then
   ctx.settle()
   return 'thread='..thread..' wait no_submission'
  end
  local ok,active_id=pcall(ctx.C.GetActiveMissionID)
  local active=ok and digits_of(ctx,active_id) or '0'
  local pick=M.thread_pick(ctx,submissions,active)
  if pick==nil then
   return wait_for_objective(ctx,thread,submissions,active)
  end
  if pick~=active and state.thread_asked~=pick then
   state.thread_asked=pick
   state.thread_pick=pick
   state.thread_waited=0
   ctx.C.SetActiveMission(ctx.u64(pick))
   return 'thread='..thread..' activate sub='..pick..' of='..#submissions
  end
  state.thread_pick=pick
  local passed=M.thread_feedback(ctx,thread,pick,active,submissions)
  if passed then
   return passed
  end
  M.thread_switch_state(ctx,pick)
  local sub=M.thread_context(ctx,pick)
  local played,arrived=M.thread_play(sub)
  local action='thread='..thread..' sub='..pick..' '..played
  local still=M.thread_stall(ctx,thread,pick,sub,arrived,submissions)
  if still then
   return action..' '..still
  end
  return action
 end}

-- The bot's own mission is another one than the rule played last (a submission that became the newest entry itself,
-- a new mission after the thread): its own per-mission fields, not the last pick's. A thread the rule takes is left
-- to the rule. Only the bot's own bookkeeping changes, nothing of X4's. The module's give cheat runs after the
-- readers, so a hand-in of the new mission gives in the reading of the switch, with that mission's own fields.
M.reader{name='thread_state',order=5,read=function(ctx)
 if not M.reading(ctx) then
  return
 end
 local state=ctx.state
 local playing=state.thread_playing
 if not ctx.mission or playing==nil or playing==ctx.mission.id then
  return
 end
 if M.thread_of(ctx)~=nil then
  return
 end
 M.thread_switch_state(ctx,ctx.mission.id)
 ctx.row_extra[#ctx.row_extra+1]='thread_fields='..ctx.mission.id
end}
