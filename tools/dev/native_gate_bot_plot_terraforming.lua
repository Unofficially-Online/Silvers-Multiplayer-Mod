-- Plot terraforming (Boso Ta's terraforming worlds, base/md/terraforming.xml), a named step of the mission bot
-- (tools/dev/native_gate_mission_bot.lua; the shared pieces in tools/dev/native_gate_bot_plot.lua). Playbook:
-- .local/mission-sweep/playbooks/plot_terraforming.json step 10 (terraforming_project_start).
--   plot_terraforming_project 95  the world's objectives build_project (its text: the project's name), neutralize
--                         (a stat's name) and build_housing (the population goal). A person opens the Terraforming menu
--                         of the world the headquarters was moved to and starts the project the objective names, or
--                         one that improves what it names. The bot reads the world's projects as that menu reads them
--                         (read only) and starts the project through the inventory family's scope, the one the menu's
--                         own Start button gets (native_gate_ui_inventory_core.lua, kind 'terraform'): the call is
--                         recorded, nothing runs here, one event every client applies in the player's scope after X4's
--                         CanStartTerraformingProject check. While a project runs: wait. Before place (100): these
--                         objectives have no target and no guidance, so the guidance flight would do nothing.
--                         Feedback: a start that leaves the world without an active project for M.BOT_TRY_READINGS
--                         readings marks that project tried, and the next reading picks another.
-- Not here: the relocation (HQ warp research, the beacon pick in Boso's talk), the resources and the drones the
-- project wants (wares into the HQ), the S/M fabrication module (the build behaviour).
-- MP: one headquarters for the player faction; in factions mode the inventory family refuses slots 2..N (the
-- terraforming state is the player faction's alone). In coop any player may start the shared world's project.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.PLOT_TERRAFORM_OBJECTIVES={build_project=true,neutralize=true,build_housing=true}
M.PLOT_TERRAFORM_HOUSING_STAT='population'   -- the stat build_housing's goal counts
M.PLOT_TERRAFORM_FACTION='player'

-- The stock UI's own declarations of these types (x4-re gamelua 08: menu_terraforming.lua, helper.lua), declared at the
-- first use: by then the stock menus have declared theirs, and LuaJIT keeps the first layout of a name (a later
-- different one is ignored without a word), so ours never decides the layout the menus use.
local TERRAFORM_TYPES={
 {'UITerraformingMissionInfo','typedef struct { MissionID missionid; bool missioncompleted; } '..
  'UITerraformingMissionInfo;'},
 {'UITerraformingProject2','typedef struct { const char* id; const char* group; const char* name; '..
  'const char* description; double duration; double repeatcooldown; uint32_t timescompleted; int32_t successchance; '..
  'bool resilient; bool showalways; int64_t price; float payoutfactor; const char* requiredresearchid; '..
  'const char* pricescale; const char* pricescaletext; bool anypredecessor; uint32_t numpredecessors; '..
  'uint32_t numpredecessorgroups; uint32_t numblockingprojects; uint32_t numconditions; uint32_t numprimaryeffects; '..
  'uint32_t numsideeffects; uint32_t numblockedprojects; uint32_t numblockedgroups; uint32_t numrebates; '..
  'uint32_t numresources; uint32_t numremovedprojects; } UITerraformingProject2;'},
 {'UITerraformingProjectEffect','typedef struct { const char* text; const char* stat; int32_t change; '..
  'uint64_t value; uint64_t minvalue; uint64_t maxvalue; bool onfail; bool issideeffect; uint32_t chance; '..
  'uint32_t setbackpercent; bool isbeneficial; } UITerraformingProjectEffect;'},
 {'UITerraformingStat','typedef struct { const char* id; const char* name; const char* description; '..
  'const char* inactivetext; const char* iconid; bool dynamic; uint64_t value; uint32_t state; bool useranges; '..
  'uint32_t numranges; } UITerraformingStat;'}}
local TERRAFORM_FUNCTIONS={
 'uint32_t GetNumHQs(const char* factionid);',
 'uint32_t GetHQs(UniverseID* result, uint32_t resultlen, const char* factionid);',
 'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
 'UITerraformingMissionInfo GetTerraformingMissionInfo(UniverseID clusterid);',
 'const char* GetTerraformingActiveProject(UniverseID clusterid);',
 'uint32_t GetNumTerraformingProjects(UniverseID clusterid, bool useevents);',
 'uint32_t GetTerraformingProjects2(UITerraformingProject2* result, uint32_t resultlen, UniverseID clusterid, '..
  'bool useevents);',
 'uint32_t GetTerraformingProjectEffects(UITerraformingProjectEffect* result, uint32_t resultlen, '..
  'UniverseID clusterid, const char* projectid);',
 'UITerraformingStat GetTerraformingStat(const char* statid);',
 'bool CanStartTerraformingProject(UniverseID clusterid, const char* projectid);',
 'void StartTerraformingProject(UniverseID clusterid, const char* projectid);'}

local declared=false
local function declare()
 if declared then
  return
 end
 declared=true
 pcall(ffi.cdef,'typedef uint64_t UniverseID;')
 pcall(ffi.cdef,'typedef uint64_t MissionID;')
 for _,entry in ipairs(TERRAFORM_TYPES) do
  if not pcall(ffi.typeof,entry[1]) then
   pcall(ffi.cdef,entry[2])
  end
 end
 for _,line in ipairs(TERRAFORM_FUNCTIONS) do
  pcall(ffi.cdef,line)
 end
end

local function text_of(pointer)
 if pointer==nil then
  return ''
 end
 return ffi.string(pointer)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The world and its projects (read only, as the Terraforming menu reads them).

-- The cluster of the player's first headquarters (where it was moved to), nil when there is none.
local function hq_cluster(ctx)
 local C=ctx.C
 local count=tonumber(C.GetNumHQs(M.PLOT_TERRAFORM_FACTION)) or 0
 if count<1 then
  return nil
 end
 local headquarters=ffi.new('UniverseID[?]',count)
 count=tonumber(C.GetHQs(headquarters,count,M.PLOT_TERRAFORM_FACTION)) or 0
 if count<1 then
  return nil
 end
 local cluster=C.GetContextByClass(headquarters[0],'cluster',false)
 if tonumber(cluster)==0 then
  return nil
 end
 return cluster
end

-- The world of that cluster is this mission's (the HQ is at the planet the mission is about).
local function world_of_mission(ctx,cluster)
 local info=ctx.C.GetTerraformingMissionInfo(cluster)
 return ctx.plain(info.missionid)==ctx.mission.id
end

local function projects_of(ctx,cluster)
 local C=ctx.C
 local list={}
 local count=tonumber(C.GetNumTerraformingProjects(cluster,false)) or 0
 if count<1 then
  return list
 end
 local buffer=ffi.new('UITerraformingProject2[?]',count)
 count=tonumber(C.GetTerraformingProjects2(buffer,count,cluster,false)) or 0
 for i=0,count-1 do
  local entry=buffer[i]
  local effects=(tonumber(entry.numprimaryeffects) or 0)+(tonumber(entry.numsideeffects) or 0)
  list[#list+1]={id=text_of(entry.id),name=text_of(entry.name),effects=effects}
 end
 return list
end

-- The stats a project improves (its beneficial primary effects): {stat id, ...}.
local function improved_stats(ctx,cluster,project)
 local stats={}
 if project.effects<1 then
  return stats
 end
 local buffer=ffi.new('UITerraformingProjectEffect[?]',project.effects)
 local count=tonumber(ctx.C.GetTerraformingProjectEffects(buffer,project.effects,cluster,project.id)) or 0
 for i=0,count-1 do
  local effect=buffer[i]
  if effect.isbeneficial and not effect.issideeffect then
   stats[#stats+1]=text_of(effect.stat)
  end
 end
 return stats
end

local function stat_name(ctx,stat)
 local ok,info=pcall(ctx.C.GetTerraformingStat,stat)
 if not ok or info==nil then
  return ''
 end
 return text_of(info.name)
end

local function named_in(text,name)
 return name~='' and text:find(name,1,true)~=nil
end

-- The stat of the project that answers the objective: wanted by id (build_housing) or named in the objective's text.
local function answering_stat(ctx,cluster,project,wanted_stat)
 for _,stat in ipairs(improved_stats(ctx,cluster,project)) do
  if stat==wanted_stat or named_in(ctx.text or '',stat_name(ctx,stat)) then
   return stat
  end
 end
 return nil
end

-- The project to start: a startable one not tried yet that the objective names, else one that improves the stat it
-- names (or the population for build_housing). Nil when none.
local function choose(ctx,cluster,tried)
 local projects=projects_of(ctx,cluster)
 local function startable(project)
  return not tried[project.id] and ctx.C.CanStartTerraformingProject(cluster,project.id)
 end
 for _,project in ipairs(projects) do
  if named_in(ctx.text or '',project.name) and startable(project) then
   return project,'named'
  end
 end
 local wanted_stat=ctx.objective_type=='build_housing' and M.PLOT_TERRAFORM_HOUSING_STAT or nil
 for _,project in ipairs(projects) do
  if startable(project) then
   local stat=answering_stat(ctx,cluster,project,wanted_stat)
   if stat then
    return project,'improves='..stat
   end
  end
 end
 return nil
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

local function terraform_state(ctx)
 local state=ctx.state.plot_terraform
 if state==nil or state.mission~=ctx.mission.id then
  state={mission=ctx.mission.id,tried={},started=nil,started_at=0}
  ctx.state.plot_terraform=state
 end
 return state
end

-- The project starts as the menu's Start button starts it: inside the inventory family's scope.
local function start(ctx,inventory,cluster,project)
 inventory.script_scope('terraform',function()
  ctx.C.StartTerraformingProject(cluster,project.id)
 end)
end

M.rule{name='plot_terraforming_project',order=95,
 when=function(ctx)
  local words=ctx.words
  return words~=nil and words.think==true and M.PLOT_TERRAFORM_OBJECTIVES[ctx.objective_type]==true
 end,
 act=function(ctx)
  local session=ctx.tools.session
  local inventory=session and session.inventory
  if not (inventory and inventory.script_scope) then
   return 'terraform needs_inventory_family'
  end
  declare()
  local cluster=hq_cluster(ctx)
  if not cluster then
   return 'terraform no_hq'
  end
  if not world_of_mission(ctx,cluster) then
   return 'terraform hq_elsewhere'
  end
  local state=terraform_state(ctx)
  local active=text_of(ctx.C.GetTerraformingActiveProject(cluster))
  if active~='' then
   state.started=nil
   return 'terraform running '..active
  end
  if state.started then
   if ctx.readings-state.started_at<M.BOT_TRY_READINGS then
    return 'terraform starting '..state.started
   end
   state.tried[state.started]=true      -- no project came of it: the next one
   state.started=nil
  end
  local project,why=choose(ctx,cluster,state.tried)
  if not project then
   return 'terraform none_startable'
  end
  state.started=project.id
  state.started_at=ctx.readings
  local ok,problem=pcall(start,ctx,inventory,cluster,project)
  if not ok then
   return 'terraform start_failed '..project.id..' '..ctx.word(problem)
  end
  return 'terraform start '..project.id..' '..why
 end}
