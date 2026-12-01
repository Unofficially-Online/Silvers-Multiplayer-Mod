-- The escort (rules of the mission bot, tools/dev/native_gate_mission_bot.lua): a ship to escort or protect is followed,
-- and the ships that attack it are fought, as a person does who escorts a trader. A ship to follow is only followed.
-- Missions (playbooks of 23 Nov): GM_Escort variants 1 and 2 (objective.escort on the trader or the miner; RML_Escort
-- commandeers enemy fighters and sends them at it, 20% at the player's own ship, more every 10 s while it flies), the
-- mentor plot's decoy escort (objective.escort, Split fighters set to faction.criminal attack it), story_boron's follow
-- of Nila (objective.follow on a Boron ship), its carrier escort across Sanctuary of Darkness (objective.custom on the
-- carrier of the mission's own faction inside a fight mission, where the fight rule would shoot the carrier), and
-- objective.protect (story_boron's Towering Wave gate, radius 15 km: an anchor that is not a ship, held in place).
--
-- Rule escort (order 240) takes, when the player has a ship and the objective's target is an object that is not
-- hostile (ctx.hostile and ctx.enemy false), and the guard (tools/dev/native_gate_bot_guard.lua, order 245) does not
-- own it (ctx.guard_protected, from the guard's reader, is set and the objective is neither escort nor follow: guard
-- holds fire around the protected object, which this rule does not):
--   escort   a ship of objective.escort or objective.protect, or a ship whose mission has the word escort or protect
--            (while the objective is none of M.BOT_ESCORT_NOT: a dock, talk, destroy ... step of that mission)
--   carrier  a ship of objective.custom in a fight mission, owned by the mission's own faction (GetMissionIDDetails
--            faction; story_boron Ch8: faction.boron, the carrier Boron's). The boarding operation (missiontype.fight,
--            custom 'Damage: Hull' on the ship to board, the mission's faction the player's) and GM_Ambush (custom
--            'Defeat Ambush' on the ambushers) do not pass: their targets belong to other factions
--   follow   a ship of objective.follow owned by the mission's faction or an ally of it (Nila: boron, the mission
--            alliance's). Stock follows are mostly chases (story_criminal's ship to rob, story_split's getaway ship,
--            story_diplomacy_intro's Scale Plate ship, story_paranid's cipher ship): those belong to other rules
--            (approach, track). Even a friendly follow is only followed: no God, and only the player's enemies are
--            fought, only after the followed ship lost hull or shield
--   anchor   objective.protect on a station, gate, highwayentrygate or object: reached and held, not followed
-- It stands aside for the built-in approach rule (300), which follows with the same calls, in one case: a ship of a
-- mission with the escort word, no attacker found, no fight just ended, no search widening and no cheat due.
-- Why 240: after undock (200: a docked ship must undock first) and board (210); before dock (250, bot/dock) and
-- targeting (250, bot/targeting, whose list has 'protect' too: an escort's ship is followed and defended, never only
-- targeted); before guard (245), which it leaves the protect objectives guard reads; before approach (300), which would
-- only follow with the guns off, and fight (400), which would shoot the friendly carrier of the Ch8 fight mission.
-- Hunt (90) takes only place objectives and track (95/96) only track and guidance objectives, so neither meets it.
--
-- What it reads (read only): the objective's target (the escorted ship, the anchor), its sector, owner, hull and shield;
-- the mission's faction; in that sector every faction's ships (GetContainedObjectsByOwner), and of each one whether the
-- player is its enemy (isenemy) or its faction is hostile to the anchor's owner (IsFactionHostileToFaction). An
-- attacker is
--   * an enemy of the player within the escort range of the anchor (M.BOT_ESCORT_RANGE for a ship, wider while its
--     health falls unexplained; M.BOT_ESCORT_ANCHOR_RANGE for an anchor that is no ship) or within
--     M.BOT_ESCORT_SELF_RANGE of the player's own ship (the ones sent at the player);
--   * a ship of a faction hostile to the anchor's owner but not to the player, within the escort range, only while
--     the anchor's hull or shield fell in the last M.BOT_ESCORT_ALARM readings (patrols and traders of a faction at war
--     with the escort's that pass by are left alone: each hit costs the player standing with them).
-- The one nearest the anchor is fought.
-- What it does (calls a person's UI makes, captured by the UI replay): SetSofttarget on the attacker, the autopilot to it
-- (StartAutoPilot) while it is farther than M.BOT_FIGHT_RANGE, nearer the fight's close-in by the throttle keys and the
-- aim assist's guns (ctx.close_in, ctx.guns); none left: the guns stop and the autopilot follows the escort again.
-- Feedback, as the deploy's ways:
--   attacker   its hull and shield, read every reading in fight range: no damage after M.BOT_ESCORT_TRY readings, the
--              next way: 'close' (throttle keys) -> 'chase' (the autopilot on the attacker, guns on) -> 'skip' (the
--              attacker is left for M.BOT_ESCORT_SKIP readings, the next one is fought or the escort followed)
--   escort     its health falling while no attacker is found: the range around it doubles, up to M.BOT_ESCORT_RANGE_MAX
--   assisted   an escorted ship (escort, carrier; never follow) under M.BOT_ESCORT_ASSIST_HULL hull: the God cheat on it
--              once (MD cue God, a health cheat), and the row says 'assisted' (0 turns this off)
-- Its state: ctx.state.escort_* (reset when the mission changes; escort_gods is kept until released). Action words:
-- 'escort follow ...', 'escort defend <attacker> way=<way> ...', 'escort clear', 'escort widen=<metres>',
-- 'escort assisted god=<id>'.
--
-- Rule escort_release (order 5, before every other rule: one reading): the God cheat's minimum hull is lifted again
-- (MD cue MinHull with hull 0, the existing cheat cue) for every ship it was raised on, once that ship is no longer
-- the objective's target for M.BOT_ESCORT_RELEASE readings or the bot plays another mission. Action words:
-- 'escort release god=<id>,<id> hull=0'. A mission that ends with no next mission leaves the hull set until the next
-- mission's first reading (rules are only asked while there is a mission).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* missionName; const char* missionDescription; int difficulty; int upkeepalertlevel; const char* threadType; const char* mainType; const char* subType; const char* subTypeName; const char* faction; int64_t reward; const char* rewardText; size_t numBriefingObjectives; int activeBriefingStep; const char* opposingFaction; const char* license; float timeLeft; double duration; bool abortable; bool hasObjective; UniverseID associatedComponent; UniverseID threadMissionID; } MissionDetails;',
  'MissionDetails GetMissionIDDetails(uint64_t missionid);',
  'bool IsFactionHostileToFaction(const char* factionid, const char* otherfactionid);',
  'bool IsFactionAllyToFaction(const char* factionid, const char* otherfactionid);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_ESCORT_RANGE=3000          -- metres around the escorted ship where its attackers are looked for
M.BOT_ESCORT_RANGE_MAX=12000     -- metres: the widest the range grows while the escort's health falls unexplained
M.BOT_ESCORT_ANCHOR_RANGE=15000  -- metres around an anchor that is no ship (story_boron's gate: radius 15 km)
M.BOT_ESCORT_SELF_RANGE=3000     -- metres around the player's own ship where the player's enemies are fought too
M.BOT_ESCORT_ALARM=6             -- readings after the anchor's health fell in which ships hostile to it count
M.BOT_ESCORT_TRY=4               -- readings in fight range without damage to the attacker before the next way
M.BOT_ESCORT_SKIP=10             -- readings an attacker that took no damage by any way is left alone
M.BOT_ESCORT_ASSIST_HULL=25      -- percent: the escort's hull under this, the God cheat on it (assisted); 0: never
M.BOT_ESCORT_RELEASE=3           -- readings the god ship is not the target before its minimum hull is lifted
M.BOT_ESCORT_WAYS={'close','chase','skip'}
-- objective types (GetActiveObjectiveType) whose ship is escorted (followed and defended)
M.BOT_ESCORT_OBJECTIVES={escort=true,protect=true}
M.BOT_ESCORT_WORDS={escort=true,protect=true}
-- objective types inside an escort or protect mission that are another step, not the escort (other rules play them)
M.BOT_ESCORT_NOT={destroy=true,attack=true,kill=true,dockat=true,dock=true,talkto=true,scan=true,board=true,
 capture=true,collect=true,deliver=true,track=true,find=true,follow=true,custom=true}
-- anchors that are no ship (held in place, not followed): only for objective.protect
M.BOT_ESCORT_ANCHORS={station=true,gate=true,highwayentrygate=true,object=true}
-- the factions whose ships are looked at (the hunt's list when it is loaded; this copy otherwise)
M.BOT_ESCORT_FACTIONS={'xenon','khaak','scaleplate','buccaneers','yaki','fallensplit','loanshark','smuggler','scavenger',
 'outlaw','criminal','holyorderfanatic','alliance','antigone','argon','boron','court','freesplit','hatikvah','holyorder',
 'kaori','ministry','paranid','pioneers','split','teladi','terran','trinity'}

local function data(ctx,object,key)
 local ok,value=pcall(ctx.env.GetComponentData,object,key)
 if ok then
  return value
 end
 return nil
end

local function text_of(pointer)
 if type(pointer)=='string' then
  return pointer
 end
 if pointer==nil then
  return ''
 end
 local ok,text=pcall(ffi.string,pointer)
 return ok and text or ''
end

-- The mission's own faction (GetMissionIDDetails faction, as the mission list reads it), nil when none is named.
function M.escort_mission_faction(ctx)
 local ok,details=pcall(ctx.C.GetMissionIDDetails,ctx.mid)
 if not ok or details==nil then
  return nil
 end
 local found,faction=pcall(function()
  return text_of(details.faction)
 end)
 if not found or faction=='' then
  return nil
 end
 return faction
end

-- The objective target's owner (a faction id), nil when it cannot be read.
local function owner_of(ctx)
 local owner=data(ctx,ctx.target_lua,'owner')
 if owner==nil or owner=='' then
  return nil
 end
 return tostring(owner)
end

-- Whether the target belongs to the mission's own faction (strict: the carrier of story_boron Ch8), or also to an ally
-- of it (with allies: a ship to follow, Nila of story_boron Ch2).
function M.escort_owned_by_mission(ctx,allies)
 local owner=owner_of(ctx)
 local faction=M.escort_mission_faction(ctx)
 if not owner or not faction then
  return false
 end
 if owner==faction then
  return true
 end
 if not allies then
  return false
 end
 local ok,ally=pcall(function()
  return ctx.C.IsFactionAllyToFaction(owner,faction)
 end)
 return ok and ally==true
end

-- What the objective asks of its target: 'escort' (follow and defend), 'follow' (only follow), 'anchor' (reach, hold
-- and defend), or nil (another rule's).
function M.escort_mode(ctx)
 if not (ctx.has_ship and ctx.kind=='object') or ctx.hostile or ctx.enemy==true then
  return nil
 end
 local objective=ctx.objective_type or ''
 -- the guard's protected object: guard holds fire around it (a protect objective, a rescue's ship)
 if ctx.guard_protected and objective~='escort' and objective~='follow' then
  return nil
 end
 if ctx.class=='ship' then
  if M.BOT_ESCORT_OBJECTIVES[objective] then
   return 'escort'
  end
  if objective=='follow' then
   return M.escort_owned_by_mission(ctx,true) and 'follow' or nil
  end
  if objective=='custom' and ctx.any(ctx.words,M.BOT_FIGHT_WORDS) then
   return M.escort_owned_by_mission(ctx,false) and 'escort' or nil
  end
  if ctx.any(ctx.words,M.BOT_ESCORT_WORDS) and not M.BOT_ESCORT_NOT[objective] then
   return 'escort'
  end
  return nil
 end
 if objective=='protect' and M.BOT_ESCORT_ANCHORS[ctx.class]==true then
  return 'anchor'
 end
 return nil
end

-- Whether the objective asks to keep its target safe (see escort_mode).
function M.escort_wanted(ctx)
 return M.escort_mode(ctx)~=nil
end

-- Hull plus shield percent of an object (what a hit takes away), nil when it cannot be read.
function M.escort_health(ctx,object)
 local hull=tonumber(data(ctx,object,'hullpercent'))
 if not hull then
  return nil
 end
 return hull+(tonumber(data(ctx,object,'shieldpercent')) or 0)
end

-- Whether a faction is hostile to the anchor's owner (X4's faction relation; false when it cannot be read).
local function hostile_to_anchor(ctx,faction,anchor_owner)
 if not anchor_owner or anchor_owner==faction then
  return false
 end
 -- the FFI lookup itself inside the pcall: an export the build lacks raises on indexing ffi.C
 local ok,hostile=pcall(function()
  return ctx.C.IsFactionHostileToFaction(faction,tostring(anchor_owner))
 end)
 return ok and hostile==true
end

-- One ship of the anchor's sector as an attacker: {id, lua, digits, distance (from the player's ship), from_anchor,
-- enemy, key (smaller is fought first)}, or nil when it is none (a friend, the anchor itself, skipped, out of range).
-- against_anchor: its faction is hostile to the anchor's owner and that counts now (see escort_find).
local function attacker(ctx,object,against_anchor,range)
 local C=ctx.C
 local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
 local id=ctx.u64(digits)
 local skipped_until=ctx.state.escort_skip[digits] or -1
 if digits==ctx.target_id or skipped_until>=ctx.readings then
  return nil
 end
 if not C.IsComponentClass(id,'ship') or C.IsComponentClass(id,'spacesuit') then
  return nil
 end
 local enemy=data(ctx,object,'isenemy')==true
 -- a ship hostile only to the anchor's owner: while the anchor is hit, or the one fought already
 if not (enemy or against_anchor or (ctx.state.escort_prey==digits and against_anchor~=nil)) then
  return nil
 end
 local from_anchor=C.GetDistanceBetween(ctx.target,id)
 local distance=C.GetDistanceBetween(ctx.ship,id)
 local near_anchor=from_anchor>=0 and from_anchor<=range
 -- the player's enemies near the player's own ship are fought too (RML_Escort sends some at the player)
 local near_self=enemy and distance>=0 and distance<=M.BOT_ESCORT_SELF_RANGE
 if distance<0 or not (near_anchor or near_self) then
  return nil
 end
 local key=from_anchor
 if not near_anchor then
  key=range+distance
 end
 return {id=id,lua=object,digits=digits,distance=distance,from_anchor=from_anchor,enemy=enemy,key=key}
end

-- The attacker to fight: in the anchor's sector, an enemy of the player within range of the anchor or within
-- M.BOT_ESCORT_SELF_RANGE of the player's ship; with anchor_hit also a ship of a faction hostile to the anchor's owner
-- within range of the anchor. The one nearest the anchor (see attacker), or nil.
function M.escort_find(ctx,range,anchor_hit)
 local sector=data(ctx,ctx.target_lua,'sectorid')
 if not sector then
  return nil
 end
 local anchor_owner=owner_of(ctx)
 local best
 for _,faction in ipairs(M.BOT_HUNT_FACTIONS or M.BOT_ESCORT_FACTIONS) do
  -- nil: never counts; false: only the prey already fought; true: counts
  local against_anchor=nil
  if hostile_to_anchor(ctx,faction,anchor_owner) then
   against_anchor=anchor_hit and true or false
  end
  local found,objects=pcall(ctx.env.GetContainedObjectsByOwner,faction,sector)
  if not found or type(objects)~='table' then
   objects={}
  end
  for _,object in ipairs(objects) do
   local candidate=attacker(ctx,object,against_anchor,range)
   if candidate and (not best or candidate.key<best.key) then
    best=candidate
   end
  end
 end
 return best
end

-- The escort's per-mission state, new for each mission.
local function escort_state(ctx)
 local state=ctx.state
 state.escort_gods=state.escort_gods or {}
 if state.escort_mission~=ctx.mission.id then
  state.escort_mission=ctx.mission.id
  state.escort_range=M.BOT_ESCORT_RANGE
  state.escort_skip={}
  state.escort_prey=nil
  state.escort_way=1
  state.escort_tries=0
  state.escort_prey_health=nil
  state.escort_health=nil
  state.escort_hull=nil
  state.escort_alarm_until=nil
 end
 return state
end

-- Follow the anchor (a ship: the autopilot on it, kept on it; anything else: to it, then held there).
local function follow(ctx,state)
 ctx.guns(false)
 if ctx.class~='ship' and ctx.near then
  ctx.settle()
  return 'hold '..ctx.target_id
 end
 if not ctx.C.IsAutoPilotActive() or state.follow~=ctx.target_id then
  state.follow=ctx.target_id
  ctx.env.StartAutoPilot(ctx.target_lua)
  return 'follow '..ctx.target_id..' autopilot'
 end
 return 'follow '..ctx.target_id
end

-- One reading of the fight on an attacker, by the current way; the way moves on when the attacker takes no damage.
local function defend(ctx,state,prey)
 if state.escort_prey~=prey.digits then
  state.escort_prey=prey.digits
  state.escort_way=1
  state.escort_tries=0
  state.escort_prey_health=nil
  state.fight_distance=nil        -- the close-in's last distance was another ship's
 end
 if state.target~=prey.digits then
  state.target=prey.digits
  ctx.C.SetSofttarget(prey.id,'')
 end
 local head='defend '..prey.digits..' from='..math.floor(prey.from_anchor)
 if prey.distance>M.BOT_FIGHT_RANGE then
  ctx.guns(false)
  if not ctx.C.IsAutoPilotActive() or state.follow~=prey.digits then
   state.follow=prey.digits
   ctx.env.StartAutoPilot(prey.lua)
  end
  return head..' approach '..math.floor(prey.distance)
 end
 -- in fight range: has the way hurt it since the last reading?
 local health=M.escort_health(ctx,prey.lua)
 if health and state.escort_prey_health and health<state.escort_prey_health then
  state.escort_tries=0
 else
  state.escort_tries=state.escort_tries+1
 end
 state.escort_prey_health=health
 local next_way=''
 if state.escort_tries>M.BOT_ESCORT_TRY then
  state.escort_way=state.escort_way+1
  state.escort_tries=0
  next_way=' next_way'
 end
 local way=M.BOT_ESCORT_WAYS[state.escort_way] or 'skip'
 if way=='skip' then
  state.escort_skip[prey.digits]=ctx.readings+M.BOT_ESCORT_SKIP
  state.escort_prey=nil
  ctx.guns(false)
  return head..' way=skip'..next_way..' '..follow(ctx,state)
 end
 if way=='chase' then
  if not ctx.C.IsAutoPilotActive() or state.follow~=prey.digits then
   state.follow=prey.digits
   ctx.env.StartAutoPilot(prey.lua)
  end
  ctx.guns(true)
  return head..' way=chase'..next_way..' fire'
 end
 state.follow=nil
 local closing=ctx.close_in(prey.lua,prey.distance)
 ctx.guns(true)
 return head..' way=close'..next_way..' '..closing..' fire'
end

-- What the reading finds for the escort (when only reads and keeps these for act): the anchor's health and whether it
-- fell, whether the assisted god cheat is due, and the attacker to fight.
local function escort_look(ctx,state,mode)
 local health=M.escort_health(ctx,ctx.target_lua)
 state.escort_falling=health~=nil and state.escort_health~=nil and health<state.escort_health
 state.escort_health=health
 if state.escort_falling then
  state.escort_alarm_until=ctx.readings+M.BOT_ESCORT_ALARM
 end
 local hit=state.escort_alarm_until~=nil and ctx.readings<=state.escort_alarm_until
 local hull=tonumber(data(ctx,ctx.target_lua,'hullpercent'))
 state.escort_hull=hull
 state.escort_god_due=mode=='escort' and ctx.class=='ship' and hull~=nil and M.BOT_ESCORT_ASSIST_HULL>0 and
  hull<M.BOT_ESCORT_ASSIST_HULL and not state.escort_gods[ctx.target_id]
 state.escort_found=nil
 if not (ctx.same_sector and ctx.distance>=0) then
  return
 end
 if mode=='follow' then
  -- a follow: the player's enemies only, only once the followed ship is hit
  if hit then
   state.escort_found=M.escort_find(ctx,state.escort_range,false)
   if state.escort_found and not state.escort_found.enemy then
    state.escort_found=nil
   end
  end
  return
 end
 local range=state.escort_range
 if ctx.class~='ship' then
  range=math.max(range,M.BOT_ESCORT_ANCHOR_RANGE)
 end
 state.escort_found=M.escort_find(ctx,range,hit)
end

-- Whether the approach rule (300) does all that is needed: a ship of an escort mission with no attacker, nothing that
-- just ended and nothing due; it follows with the same calls (the autopilot kept on the ship, guns off).
local function approach_covers(ctx,state)
 if not (ctx.class=='ship' and ctx.words.escort) then
  return false
 end
 if state.escort_found or state.escort_prey or state.escort_god_due then
  return false
 end
 local widen_due=state.escort_falling and state.escort_range<M.BOT_ESCORT_RANGE_MAX and ctx.same_sector
 return not widen_due
end

M.rule{name='escort',order=240,
 when=function(ctx)
  local mode=M.escort_mode(ctx)
  if not mode then
   return false
  end
  local state=escort_state(ctx)
  state.escort_now=mode
  escort_look(ctx,state,mode)
  return not approach_covers(ctx,state)
 end,
 act=function(ctx)
  local state=ctx.state
  local parts={'escort'}
  if state.escort_god_due then
   state.escort_gods[ctx.target_id]={lua=ctx.target_lua,mission=ctx.mission.id,away=0}
   ctx.cheat('God',{ship=ctx.target_lua})
   parts[#parts+1]='assisted god='..ctx.target_id..' hull='..math.floor(state.escort_hull)
  end
  -- another sector than the escort: catch up first
  if not ctx.same_sector or ctx.distance<0 then
   parts[#parts+1]=follow(ctx,state)..' catch_up'
   return table.concat(parts,' ')
  end
  local prey=state.escort_found
  if prey then
   parts[#parts+1]=defend(ctx,state,prey)
   return table.concat(parts,' ')
  end
  if state.escort_prey then
   state.escort_prey=nil
   parts[#parts+1]='clear'
  end
  -- the escort's health falls and nobody is found: look farther around it from the next reading (a follow only
  -- follows; its range stays)
  if state.escort_now~='follow' and state.escort_falling and state.escort_range<M.BOT_ESCORT_RANGE_MAX then
   state.escort_range=math.min(state.escort_range*2,M.BOT_ESCORT_RANGE_MAX)
   parts[#parts+1]='widen='..state.escort_range
  end
  parts[#parts+1]=follow(ctx,state)
  return table.concat(parts,' ')
 end}

-- The god ships whose minimum hull is to be lifted now (sorted digits): another mission, or not the objective's target
-- for M.BOT_ESCORT_RELEASE readings. Counts the readings away (each reading asks this once: the first rule).
local function release_due(ctx)
 -- a reading without a mission (or a ctx made by hand) has nothing to release
 if not (ctx.state and ctx.mission) then
  return nil
 end
 local gods=ctx.state.escort_gods
 if not gods or next(gods)==nil then
  return nil
 end
 local due={}
 for digits,god in pairs(gods) do
  if digits==ctx.target_id and god.mission==ctx.mission.id then
   god.away=0
  else
   god.away=god.away+1
  end
  if god.mission~=ctx.mission.id or god.away>=M.BOT_ESCORT_RELEASE then
   due[#due+1]=digits
  end
 end
 if #due==0 then
  return nil
 end
 table.sort(due)
 return due
end

M.rule{name='escort_release',order=5,
 when=function(ctx)
  local due=release_due(ctx)
  if not due then
   return false
  end
  ctx.state.escort_release_due=due
  return true
 end,
 act=function(ctx)
  local state=ctx.state
  local due=state.escort_release_due
  state.escort_release_due=nil
  for _,digits in ipairs(due) do
   ctx.cheat('MinHull',{ship=state.escort_gods[digits].lua,hull=0})
   state.escort_gods[digits]=nil
  end
  return 'escort release god='..table.concat(due,',')..' hull=0'
 end}
