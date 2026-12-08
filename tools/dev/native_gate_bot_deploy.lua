-- The deploy rule (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 95: after the hunt at 90,
-- which takes fight objectives only, and before the built-in place rule at 100, whose deploy it replaces for the
-- objectives it knows). It plays a deploy objective at a place the way a person does, from what the objective says:
--   deploy     (objective type 'deploy': GM_DeployInPlace, the guilds' "Setup Satellites" submissions): the kind the
--              objective's text names (the deployables' own names, then the kind words; the encyclopedia reference
--              when it names a deployable) and the count it still needs (maximum - current, 1 when it counts nothing).
--              Only that macro is stocked (the Stock cheat: the count and M.BOT_GIVE_SPARE more; again when the ship
--              runs out) and launched, one a reading, and only inside the objective's radius: X4's in-range wording
--              of the objective (rml_deployinplace UpdateBriefing: the far wording is the in-range one and more)
--              says where the ship is; outside it the guidance autopilot is asked again.
--   coverage   (objective type 'achieve_coverage': GM_AchieveCoverage, the guilds' coverage submissions): an advanced
--              satellite first, at the centre; then satellites on the hexagon points around it
--              (native_gate_bot_deploy_spread.lua) until the coverage reaches what the objective asks. X4 shows the
--              coverage progress only while player.entity is inside the circle (rml_achievecoverage ReachedArea),
--              which for player 2 follows player 1: after M.BOT_DEPLOY_BLIND_OUTSIDE readings at the guidance without
--              it, the satellites go out anyway ('blind'; the coverage is counted for any launch in the sector) and
--              the mission's end or the progress appearing tells the rest.
--   resource   (a find objective whose encyclopedia reference is a mineable ware: GM_Find_Resources, the guilds'
--              "Price Dumping" submissions): resource probes only, one at the centre, then on a spiral around it.
-- Feedback: a launch that leaves the objective's progress and text where they were for M.BOT_TRY_READINGS readings is
-- followed by the next way (deploy: the same macro after the guidance again; when the objective names no macro, the
-- named kind's other macros; when it names no kind either, every kind's; coverage and resource: the next point of the
-- pattern). A named macro is kept to: GM_DeployInPlace counts only the macros it names ($DeployableMacros), and plain
-- or tracker mines in the shared universe go off on NPC traffic and cost the player faction's relations for every
-- client. State per mission id (ctx.state.deploy_missions), so each submission of a guild thread starts afresh.
-- No deploy on a find or fly-to objective that is no resource find (GM_TrackShip's "Find: Tagged ship", live 23 Nov:
-- the built-in place rule launched satellites, mines and laser towers there): the place rule is wrapped below so that
-- it only flies the guidance for those. Integration (docs/MISSION-BOT-RULES.md): native_gate_bot_track.lua (rule
-- track, also order 95) takes the intelligence finds that name no mineable ware and stands aside for the resource
-- finds, which are this rule's; rule search (95) takes the other finds of an area (GM_FindObject) and leaves the
-- resource finds here too. The wrapper stays in this file: it covers the finds that no rule of their own takes and the
-- fly-to steps of missions with deploy words (the guidance asked again every M.BOT_GUIDANCE_AGAIN readings instead of
-- launches).
-- Unknown objective type ('' : no objective reader or X4 named none): the built-in place rule answers as before.
-- Calls: ToggleAutoPilot, StartAutoPilot, StopAutoPilot, the Launch* calls (all captured: the autopilot and flight
-- families of presentation/ui/replay/ui_replay.h), the Stock cheat (AddUITriggeredEvent, K.GLOBALS). Everything else is a read.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_DEPLOY_ORDER=95
M.BOT_DEPLOY_STOCK_MAX=12        -- units of one macro the Stock cheat puts on the ship at once
M.BOT_DEPLOY_STOCK_TIMES=6       -- Stock cheats of one macro per mission at most
M.BOT_DEPLOY_STOCK_SETTLE=2      -- readings after a Stock cheat before the ship's own count is trusted again
M.BOT_DEPLOY_NUDGE_EVERY=3       -- readings outside the radius between two guidance autopilot requests
M.BOT_DEPLOY_ROUNDS=2            -- times the deploy ways are gone through before the rule gives up
M.BOT_DEPLOY_WORDING_WAIT=3      -- readings at the guidance with one wording seen before the ship counts as inside
M.BOT_DEPLOY_BLIND_OUTSIDE=6     -- coverage: readings at the guidance without progress before launching anyway

-- The deployable kinds: their launch call, the name of their stock reads (GetNumAll<count>, GetAll<count>), their
-- macros in the order they are tried, and the words that name them in an objective's text (English Lua patterns,
-- matched as whole words: 'mines?' is no 'mineral'; the macros' own names, read from X4, come first).
M.BOT_DEPLOY_KINDS={
 satellite={call='LaunchSatellite',count='Satellites',
  macros={'eq_arg_satellite_01_macro','eq_arg_satellite_02_macro'},words={'satellites?'}},
 navbeacon={call='LaunchNavBeacon',count='NavBeacons',
  macros={'env_deco_nav_beacon_t1_macro'},words={'beacons?'}},
 probe={call='LaunchResourceProbe',count='ResourceProbes',
  macros={'eq_arg_resourceprobe_01_macro'},words={'probes?'}},
 mine={call='LaunchMine',count='Mines',
  macros={'weapon_gen_mine_03_macro','weapon_gen_mine_02_macro','weapon_gen_mine_01_macro'},words={'mines?'}},
 lasertower={call='LaunchLaserTower',count='LaserTowers',
  macros={'ship_gen_xs_lasertower_01_a_macro','ship_gen_s_lasertower_01_a_macro'},
  words={'laser towers?','lasertowers?'}},
}
-- English words that name one macro (when X4's own macro names cannot be read): GM_DeployInPlace's mines are the
-- Friend/Foe ones (weapon_gen_mine_03_macro), and the text then names no other macro that counts.
M.BOT_DEPLOY_MACRO_WORDS={
 {pattern='friend/foe',kind='mine',macro='weapon_gen_mine_03_macro'},
 {pattern='%f[%a]tracker mines?%f[%A]',kind='mine',macro='weapon_gen_mine_02_macro'},
 {pattern='%f[%a]advanced satellites?%f[%A]',kind='satellite',macro='eq_arg_satellite_02_macro'},
}
-- The order the kinds are tried in when the objective's text names none.
M.BOT_DEPLOY_KIND_ORDER={'satellite','mine','lasertower','navbeacon','probe'}
-- The ware transports of mineable wares (ore, silicon, ice, nividium: solid; helium, hydrogen, methane: liquid).
M.BOT_DEPLOY_MINEABLE={solid=true,liquid=true}

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* macro; const char* ware; uint32_t amount; uint32_t capacity; } AmmoData;',
  'uint32_t GetNumAllSatellites(UniverseID defensibleid);',
  'uint32_t GetAllSatellites(AmmoData* result, uint32_t resultlen, UniverseID defensibleid);',
  'uint32_t GetNumAllNavBeacons(UniverseID defensibleid);',
  'uint32_t GetAllNavBeacons(AmmoData* result, uint32_t resultlen, UniverseID defensibleid);',
  'uint32_t GetNumAllResourceProbes(UniverseID defensibleid);',
  'uint32_t GetAllResourceProbes(AmmoData* result, uint32_t resultlen, UniverseID defensibleid);',
  'uint32_t GetNumAllMines(UniverseID defensibleid);',
  'uint32_t GetAllMines(AmmoData* result, uint32_t resultlen, UniverseID defensibleid);',
  'uint32_t GetNumAllLaserTowers(UniverseID defensibleid);',
  'uint32_t GetAllLaserTowers(AmmoData* result, uint32_t resultlen, UniverseID defensibleid);'}) do
 pcall(ffi.cdef,line)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the objective asks.

-- An objective's text as a key: lower case, every number one '#' (the count left changes it at each unit), one blank.
function M.deploy_text_key(text)
 local key=tostring(text or ''):lower()
 key=key:gsub('%d+','#')
 key=key:gsub('%s+',' ')
 key=key:gsub('^ ',''):gsub(' $','')
 return key
end

-- The mineable ware a find objective names by its encyclopedia reference (the active step's first, then any step's).
function M.deploy_resource_ware(ctx)
 local reference=ctx.env and ctx.env.GetMissionObjectiveEncyclopediaReference
 if not reference then
  return nil
 end
 local steps={}
 if (ctx.objective_step or 0)>0 then
  steps[#steps+1]=ctx.objective_step
 end
 for step=1,10 do
  steps[#steps+1]=step
 end
 for _,step in ipairs(steps) do
  local ok,library,item=pcall(reference,ctx.mission_lua,step)
  if ok and type(item)=='string' and item~='' then
   local read,transport=pcall(ctx.env.GetWareData,item,'transport')
   if read and M.BOT_DEPLOY_MINEABLE[tostring(transport)] then
    return item
   end
  end
 end
 return nil
end

-- What the place objective asks of the deployables: 'deploy', 'coverage', 'resource', 'no_deploy' (a find or fly-to
-- step that is no resource find), or nil (not a place objective, or not known: the built-in rules answer).
function M.deploy_mode(ctx)
 if not ctx.has_ship or ctx.kind~='place' then
  return nil
 end
 local objective=tostring(ctx.objective_type or ''):lower()
 if objective:find('coverage',1,true) then
  return 'coverage'
 end
 if objective:find('deploy',1,true) then
  return 'deploy'
 end
 local finding=objective:match('find$')~=nil
 if (finding or (objective=='' and (ctx.words or {}).find)) and M.deploy_resource_ware(ctx) then
  return 'resource'
 end
 if finding or objective:match('flyto$') then
  return 'no_deploy'
 end
 return nil
end

-- The kind (and, when the objective names it, the macro) of the objective's deployable: {kind, macro} or nil. In
-- this order: X4's own macro names in the text, the English macro words, the step's encyclopedia reference, the kind
-- words.
function M.deploy_kind_of(ctx)
 local text=tostring(ctx.text or ''):lower()
 local named=M.deploy_kind_by_name(ctx,text)
 named=named or M.deploy_kind_by_macro_words(text)
 named=named or M.deploy_kind_of_reference(ctx)
 named=named or M.deploy_kind_by_words(text)
 return named
end

-- The deployables' own names (X4's, in the game's language) in the text: the longest match names the macro.
function M.deploy_kind_by_name(ctx,text)
 local best
 for _,kind in ipairs(M.BOT_DEPLOY_KIND_ORDER) do
  for _,macro in ipairs(M.BOT_DEPLOY_KINDS[kind].macros) do
   local ok,name=pcall(ctx.env.GetMacroData,macro,'name')
   name=ok and type(name)=='string' and name:lower() or ''
   if name~='' and text:find(name,1,true) and (not best or #name>best.length) then
    best={kind=kind,macro=macro,length=#name}
   end
  end
 end
 return best
end

-- The English words that name one macro.
function M.deploy_kind_by_macro_words(text)
 for _,entry in ipairs(M.BOT_DEPLOY_MACRO_WORDS) do
  if text:find(entry.pattern) then
   return {kind=entry.kind,macro=entry.macro}
  end
 end
 return nil
end

-- The kind words, as whole words.
function M.deploy_kind_by_words(text)
 for _,kind in ipairs(M.BOT_DEPLOY_KIND_ORDER) do
  for _,word in ipairs(M.BOT_DEPLOY_KINDS[kind].words) do
   if text:find('%f[%a]'..word..'%f[%A]') then
    return {kind=kind}
   end
  end
 end
 return nil
end

-- The encyclopedia reference of the active step, when it names a deployable's macro: {kind, macro} or nil.
function M.deploy_kind_of_reference(ctx)
 local reference=ctx.env.GetMissionObjectiveEncyclopediaReference
 if not reference then
  return nil
 end
 local ok,library,item=pcall(reference,ctx.mission_lua,math.max(1,ctx.objective_step or 1))
 if not ok or type(item)~='string' then
  return nil
 end
 for _,kind in ipairs(M.BOT_DEPLOY_KIND_ORDER) do
  for _,macro in ipairs(M.BOT_DEPLOY_KINDS[kind].macros) do
   if macro==item then
    return {kind=kind,macro=macro}
   end
  end
 end
 return nil
end

-- How many units the objective still needs: its maximum less its current, 1 when it counts nothing.
function M.deploy_needed(ctx)
 if (ctx.maximum or 0)>0 then
  return math.max(0,ctx.maximum-ctx.current)
 end
 return 1
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The ship's deployables: its stock and the Stock cheat, the launch.

-- The ship's units of a macro (the stock menus' reads), or nil when they cannot be read.
function M.deploy_aboard(ctx,kind,macro)
 local name=M.BOT_DEPLOY_KINDS[kind].count
 local C=ctx.C
 local ship=ctx.own_ship()
 local ok,count=pcall(function()
  return C['GetNumAll'..name](ship)
 end)
 if not ok or count==nil then
  return nil
 end
 count=tonumber(count) or 0
 if count==0 then
  return 0
 end
 local list=ffi.new('AmmoData[?]',count)
 local read,got=pcall(function()
  return C['GetAll'..name](list,count,ship)
 end)
 if not read then
  return nil
 end
 for i=0,(tonumber(got) or 0)-1 do
  if list[i].macro~=nil and ffi.string(list[i].macro)==macro then
   return tonumber(list[i].amount) or 0
  end
 end
 return 0
end

-- The Stock cheat when the ship has none of the macro left (the ship's read, or the bot's own count while a cheat
-- settles or nothing can be read): the action text, or nil when the ship has some.
function M.deploy_stock(ctx,S,kind,macro,needed)
 local aboard=M.deploy_aboard(ctx,kind,macro)
 local stocked_at=S.stocked_at[macro]
 if aboard==nil or (stocked_at and ctx.readings-stocked_at<M.BOT_DEPLOY_STOCK_SETTLE) then
  aboard=S.left[macro] or 0
 end
 if aboard>0 then
  return nil
 end
 local times=S.stocks[macro] or 0
 if times>=M.BOT_DEPLOY_STOCK_TIMES then
  return 'stock_exhausted '..macro
 end
 local amount=math.min(M.BOT_DEPLOY_STOCK_MAX,needed+M.BOT_GIVE_SPARE)
 S.stocks[macro]=times+1
 S.left[macro]=amount
 S.stocked_at[macro]=ctx.readings
 S.launched_mark=nil
 ctx.cheat('Stock',{ship=ctx.lua_id(ctx.own_ship()),macro=macro,amount=amount})
 return 'stock '..macro..'='..amount
end

-- One unit of the macro from the player's own ship (the deploy menus' call); the feedback waits for its effect.
function M.deploy_launch(ctx,S,kind,macro,mark)
 local spec=M.BOT_DEPLOY_KINDS[kind]
 ctx.C[spec.call](ctx.own_ship(),macro)
 S.left[macro]=math.max(0,(S.left[macro] or 0)-1)
 S.launches=S.launches+1
 S.launched_mark=mark
 S.try=0
 return 'launch '..kind..' '..macro..' n='..S.launches
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Where the ship is, and the feedback.

-- The objective's wording against the other wordings seen for this mission: 'in' (the in-range wording: a far one
-- is it and more), 'out' (the far wording) or 'unknown' (one wording seen so far).
function M.deploy_form(S,key)
 for seen in pairs(S.forms) do
  if seen~=key and #seen>#key and seen:sub(1,#key)==key then
   return 'in'
  end
  if seen~=key and #key>#seen and key:sub(1,#seen)==seen then
   return 'out'
  end
 end
 return 'unknown'
end

-- The digits of the sector the player's ship is in ('' when it cannot be read).
function M.deploy_ship_sector(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return '',nil
 end
 return ctx.plain(ctx.env.ConvertIDTo64Bit(sector)),sector
end

-- Whether a coverage objective's launches count here. The objective shows its progress (coverage of the circle) only
-- while player.entity is inside the circle; for player 2 that is player 1's position (playbook MP risk), so after
-- M.BOT_DEPLOY_BLIND_OUTSIDE readings at the guidance without it the ship counts as inside from then on (S.blind):
-- the coverage is computed for any launch in the sector.
function M.deploy_inside_coverage(ctx,S)
 if ctx.maximum>0 then
  return true
 end
 if (S.outside or 0)>=M.BOT_DEPLOY_BLIND_OUTSIDE then
  S.blind=true
 end
 return S.blind==true
end

-- Whether the ship, arrived at the guidance, is where its launches count: true, or false and the reason.
function M.deploy_inside(ctx,S,mode,key)
 if mode=='coverage' then
  return M.deploy_inside_coverage(ctx,S),'no_coverage_progress'
 end
 if mode=='resource' then
  -- a probe counts anywhere in the find sector (rml_find_resources CheckMissionStatus: launched in $Space)
  local sector=M.deploy_ship_sector(ctx)
  return ctx.target_id=='0' or sector==ctx.target_id,'other_sector'
 end
 local form=M.deploy_form(S,key)
 if form=='unknown' then
  -- one wording seen so far: X4 checks every 5 s whether the player is in the area (ReachedArea) and then changes
  -- it; after M.BOT_DEPLOY_WORDING_WAIT readings without a change the mission has one wording and the ship is there
  S.wording_wait=(S.wording_wait or 0)+1
  return S.wording_wait>M.BOT_DEPLOY_WORDING_WAIT,'wording_wait'
 end
 return form=='in','far_wording'
end

-- Outside the radius after the autopilot stopped: the guidance autopilot again (Shift+A), every few readings.
function M.deploy_nudge(ctx,S,why)
 S.outside=(S.outside or 0)+1
 if S.outside%M.BOT_DEPLOY_NUDGE_EVERY==1 then
  ctx.C.ToggleAutoPilot(false)
  return 'outside '..why..' guidance again'
 end
 return 'outside '..why..' wait'
end

-- The feedback of the last launch: 'first' (none waits), 'moved' (the progress or the text changed since), 'wait'
-- (not yet M.BOT_TRY_READINGS readings), 'stale' (it changed nothing: the next way).
function M.deploy_feedback(ctx,S,mark)
 if S.launched_mark==nil then
  return 'first'
 end
 if S.launched_mark~=mark then
  S.launched_mark=nil
  return 'moved'
 end
 S.try=S.try+1
 if S.try<M.BOT_TRY_READINGS then
  return 'wait'
 end
 S.launched_mark=nil
 return 'stale'
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Deploy: the objective's kind and count.

-- The ways of a deploy objective, in order, and what the objective named (for the row):
--   a macro named      that macro, then the same after the guidance again; nothing else (only it counts)
--   a kind named       its first macro, the same after the guidance again, then the kind's other macros
--   nothing named      every kind's macros, in M.BOT_DEPLOY_KIND_ORDER
function M.deploy_ways(ctx)
 local named=M.deploy_kind_of(ctx)
 local ways={}
 local seen={}
 local function add(kind,macro,nudge)
  local key=macro..(nudge and '+nudge' or '')
  if not seen[key] then
   seen[key]=true
   ways[#ways+1]={kind=kind,macro=macro,nudge=nudge}
  end
 end
 if named and named.macro then
  add(named.kind,named.macro,false)
  add(named.kind,named.macro,true)
  return ways,named.macro
 end
 if named then
  local macros=M.BOT_DEPLOY_KINDS[named.kind].macros
  add(named.kind,macros[1],false)
  add(named.kind,macros[1],true)
  for _,macro in ipairs(macros) do
   add(named.kind,macro,false)
  end
  return ways,named.kind
 end
 for _,kind in ipairs(M.BOT_DEPLOY_KIND_ORDER) do
  for _,macro in ipairs(M.BOT_DEPLOY_KINDS[kind].macros) do
   add(kind,macro,false)
  end
 end
 return ways,'unknown'
end

-- One reading of a deploy objective inside its radius.
function M.deploy_units(ctx,S,feedback,mark)
 if not S.ways then
  S.ways,S.named=M.deploy_ways(ctx)
  S.way=1
 end
 if feedback=='stale' then
  S.way=S.way+1
  if S.way>#S.ways then
   S.way=1
   S.rounds=(S.rounds or 1)+1
  end
 end
 if (S.rounds or 1)>M.BOT_DEPLOY_ROUNDS then
  return 'gave_up ways='..#S.ways
 end
 local way=S.ways[S.way]
 local where='way='..S.way..'/'..#S.ways..' named='..S.named
 if way.nudge and S.nudged~=S.way then
  S.nudged=S.way
  ctx.C.ToggleAutoPilot(false)
  return 'guidance again '..where
 end
 local needed=M.deploy_needed(ctx)
 local stocked=M.deploy_stock(ctx,S,way.kind,way.macro,needed)
 if stocked then
  return stocked..' '..where
 end
 return M.deploy_launch(ctx,S,way.kind,way.macro,mark)..'/'..needed..' '..where
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

-- The key of the guidance flight (ctx.fly_guidance asks the autopilot again when it changes): the mission and its
-- objective step for a deploy or coverage objective, whose wording changes as the ship enters or leaves the area and
-- as units count while the guidance stays; the text too for a resource find, whose next ware is a new guidance.
function M.deploy_guidance_key(ctx,mode,key)
 local base=ctx.mission.id..' step '..tostring(ctx.objective_step or 0)
 if mode=='resource' then
  return base..' '..key
 end
 return base
end

-- This mission's deploy state (ctx.state.deploy_missions[<mission id>]).
function M.deploy_state(ctx)
 local all=ctx.state.deploy_missions or {}
 ctx.state.deploy_missions=all
 local id=ctx.mission.id
 if not all[id] then
  all[id]={forms={},left={},stocks={},stocked_at={},launches=0,try=0,spot=0,spot_way=1}
 end
 return all[id]
end

local DEPLOY_MODES={deploy=true,coverage=true,resource=true}

M.rule{name='deploy',order=M.BOT_DEPLOY_ORDER,
 when=function(ctx)
  return DEPLOY_MODES[M.deploy_mode(ctx) or '']==true
 end,
 act=function(ctx)
  ctx.guns(false)
  local mode=M.deploy_mode(ctx)
  local S=M.deploy_state(ctx)
  local key=M.deploy_text_key(ctx.text)
  S.forms[key]=true
  if mode=='resource' and S.step_key~=key then
   M.deploy_spread_reset(ctx,S,key)   -- a new find step (another ware): its own guidance, its own search
  end
  if S.leg then
   local leg_row=M.deploy_leg_step(ctx,S)
   if leg_row then
    return 'deploy '..mode..' '..leg_row
   end
  end
  local flight=ctx.fly_guidance(M.deploy_guidance_key(ctx,mode,key),true)
  if flight~='guidance arrived' then
   return 'deploy '..mode..' '..flight
  end
  local inside,why=M.deploy_inside(ctx,S,mode,key)
  if not inside and why=='wording_wait' then
   return 'deploy '..mode..' wording wait='..S.wording_wait
  end
  if not inside then
   return 'deploy '..mode..' '..M.deploy_nudge(ctx,S,why)
  end
  S.outside=0
  if ctx.maximum>0 and ctx.current>=ctx.maximum then
   return 'deploy '..mode..' done '..ctx.progress
  end
  -- 'blind': coverage launches without the progress shown (player 2, see M.deploy_inside_coverage)
  local label=mode
  if S.blind and ctx.maximum<=0 then
   label=mode..' blind'
  end
  local mark=ctx.progress..'|'..key
  local feedback=M.deploy_feedback(ctx,S,mark)
  if feedback=='wait' then
   return 'deploy '..label..' wait try='..S.try..' n='..S.launches
  end
  if mode=='deploy' then
   return 'deploy '..label..' '..M.deploy_units(ctx,S,feedback,mark)
  end
  return 'deploy '..label..' '..M.deploy_spread(ctx,S,mode,feedback,mark)
 end}

-- The built-in place rule, wrapped: on a find or fly-to objective that is no resource find (a ship to track, an
-- object to find) it flies the guidance and deploys nothing.
local function builtin_place()
 for _,rule in ipairs(M.rules) do
  if rule.name=='place' then
   return rule
  end
 end
 return nil
end

local place=builtin_place()
if place then
 local place_act=place.act
 M.rule{name='place',order=place.order,when=place.when,
  act=function(ctx)
   if M.deploy_mode(ctx)=='no_deploy' then
    ctx.guns(false)
    return ctx.fly_guidance(ctx.text,false)..' no_deploy objtype='..tostring(ctx.objective_type)
   end
   return place_act(ctx)
  end}
end
