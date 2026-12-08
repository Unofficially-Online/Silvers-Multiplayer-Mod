-- The research rule (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 80, before the hunt and the
-- guidance flight): an objective of type research (MD objective.research, read by the objective reader as
-- ctx.objective_type 'research'): the HQ plot's "research anything" step (its target is the headquarters, so the
-- approach rule would only fly there) and the steps that name one research (the objective's text is the research
-- ware's name, no target, so the place rule would fly the guidance and stand there). A person opens the research menu,
-- which works from anywhere, and presses Start on the research the mission names; so does the bot:
--   which    the research the objective names: the encyclopedia reference of the mission's step, else the research
--            ware whose name the objective's text is (or holds); an objective that names none ("any research") takes the
--            available research with the fewest resources. A named research whose precursors are not researched yet:
--            its first missing precursor first, as a person would (up to M.BOT_RESEARCH_DEPTH steps back).
--   where    the research modules of this client's own faction's headquarters, as the research menu lists them
--            (GetHQs of the own faction, GetResearchModules), inside the client's faction view (the inventory family's
--            own_view and own_faction: in factions mode slot k's own headquarters); an idle one (state 'empty', not
--            hacked), as the menu's Start button takes it.
--   wares    the research's resources short at the module (GetAmountOfWareAvailable): the wares cheat first (MD cue
--            BotResearchWares of tools/dev/native_gate_bot_research.xml, a person's UI event: the HQ gets what it
--            lacks of the research's resources, on every client in this player's scope), the start at the next reading;
--            while the research waits for resources the cheat again every M.BOT_TRY_READINGS readings, at most
--            M.BOT_RESEARCH_GIVES times.
--   start    StartResearch(ware, module) inside the inventory family's script scope (S.inventory.script_scope
--            'research', the same scope as the research menu's Start button and the script op inv_research, proven
--            for player 1 and player 2 in run hq22): the call is recorded, not run, and becomes one event of this
--            client's slot that every client applies at the same tick (players/inventory/ui_inventory.h). The family's
--            counters say whether the click was captured or refused (row: captured / refused). Without the inventory
--            family nothing is called (row: no_inventory_family): StartResearch outside its scope is no captured call.
--   feedback the module's state names the research (producing, waitingforresources): started. Still idle after
--            M.BOT_TRY_READINGS readings: started again at the next idle module, at most M.BOT_RESEARCH_TRIES times
--            (row: gave_up). Researched (HasResearched): done; the mission's next step follows from MD.
-- Reads only, besides the two captured calls (the cheat's AddUITriggeredEvent, the scoped StartResearch).
-- State: ctx.state.research_<...> per mission (the mission's digits as the key).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'uint32_t GetNumHQs(const char* factionid);',
  'uint32_t GetHQs(UniverseID* result, uint32_t resultlen, const char* factionid);',
  'uint32_t GetNumResearchModules(UniverseID containerid);',
  'uint32_t GetResearchModules(UniverseID* result, uint32_t resultlen, UniverseID containerid);',
  'uint32_t GetNumWares(const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);',
  'uint32_t GetWares(const char** result, uint32_t resultlen, const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);',
  'bool HasResearched(const char* wareid);',
  'uint32_t GetAmountOfWareAvailable(const char* wareid, UniverseID productionmoduleid);',
  'void StartResearch(const char* wareid, UniverseID researchmoduleid);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_RESEARCH_TRIES=3      -- starts of one research before the rule gives up on it
M.BOT_RESEARCH_GIVES=3      -- wares cheats for one research while it waits for its resources
M.BOT_RESEARCH_DEPTH=8      -- precursor steps the rule goes back from the named research
M.BOT_RESEARCH_STEPS=10     -- briefing steps whose encyclopedia reference may name the research
M.BOT_RESEARCH_RUNNING={producing=true,waitingforresources=true}

-- The inventory family of this client's session (native_gate_probe.lua: S.inventory), or nil when it is off.
function M.research_family(ctx)
 local session=ctx.tools and ctx.tools.session
 return type(session)=='table' and session.inventory or nil
end

-- fn inside this client's faction view (the family's own_view; without the family, fn as it is).
function M.research_view(ctx,fn)
 local family=M.research_family(ctx)
 if family and family.own_view then
  return family.own_view(fn)
 end
 return fn()
end

-- The research wares the research menu lists: the research wares of the ware database that are known researchables.
function M.research_list(ctx)
 local out={}
 local count=tonumber(ctx.C.GetNumWares('',true,'','hidden')) or 0
 if count<1 then
  return out
 end
 local buffer=ffi.new('const char*[?]',count)
 count=tonumber(ctx.C.GetWares(buffer,count,'',true,'','hidden')) or 0
 for i=0,count-1 do
  local ware=ffi.string(buffer[i])
  if ctx.env.IsKnownItem and ctx.env.IsKnownItem('researchables',ware) then
   out[#out+1]=ware
  end
 end
 table.sort(out)
 return out
end

local function data(ctx,ware,key)
 local ok,value=pcall(ctx.env.GetWareData,ware,key)
 return ok and value or nil
end

local function researched(ctx,ware)
 return M.research_view(ctx,function()
  return ctx.C.HasResearched(ware)==true
 end)
end

-- The research the objective names: the mission step's encyclopedia reference, else the ware whose name is the
-- objective's text (exactly, else the longest name the text holds); nil when it names none.
function M.research_named(ctx,list)
 local set={}
 for _,ware in ipairs(list) do
  set[ware]=true
 end
 local env=ctx.env
 if env.GetMissionObjectiveEncyclopediaReference then
  local steps={}
  if (ctx.objective_step or 0)>0 then
   steps[1]=ctx.objective_step
  end
  for step=1,M.BOT_RESEARCH_STEPS do
   steps[#steps+1]=step
  end
  for _,step in ipairs(steps) do
   local ok,_,item=pcall(env.GetMissionObjectiveEncyclopediaReference,ctx.mission_lua,step)
   if ok and type(item)=='string' and set[item] then
    return item
   end
  end
 end
 local text=tostring(ctx.text or '')
 if text=='' then
  return nil
 end
 local best
 local length
 for _,ware in ipairs(list) do
  local name=tostring(data(ctx,ware,'name') or '')
  if name~='' then
   if name==text then
    return ware
   end
   if text:find(name,1,true) and (not length or #name>length) then
    best=ware
    length=#name
   end
  end
 end
 return best
end

-- The precursors of a research that are not researched yet (mission-only ones are no requirement: the menu shows a
-- research whose precursors are all mission-only as a first one).
local function missing_precursors(ctx,ware)
 local out={}
 for _,precursor in ipairs(data(ctx,ware,'researchprecursors') or {}) do
  if not data(ctx,precursor,'ismissiononly') and not researched(ctx,precursor) then
   out[#out+1]=precursor
  end
 end
 return out
end

-- The research to start for the goal: the goal itself, or the first missing precursor down the chain; nil when the
-- chain goes deeper than M.BOT_RESEARCH_DEPTH.
function M.research_next(ctx,goal)
 local ware=goal
 for _=1,M.BOT_RESEARCH_DEPTH do
  local missing=missing_precursors(ctx,ware)
  if #missing==0 then
   return ware
  end
  ware=missing[1]
 end
 return nil
end

local function resource_total(ctx,ware)
 local total=0
 for _,resource in ipairs(data(ctx,ware,'resources') or {}) do
  total=total+(tonumber(resource.amount) or 0)
 end
 return total
end

-- An objective that names no research: the available one (not researched, not mission-only, precursors researched)
-- with the fewest resources, then by name.
function M.research_any(ctx,list)
 local best
 local cost
 for _,ware in ipairs(list) do
  local available=not data(ctx,ware,'ismissiononly') and not researched(ctx,ware) and #missing_precursors(ctx,ware)==0
  if available then
   local total=resource_total(ctx,ware)
   if not cost or total<cost then
    best=ware
    cost=total
   end
  end
 end
 return best
end

-- The headquarters of this client's own faction and its research modules, as the research menu finds them:
-- {hq=<UniverseID>, modules={{id=<UniverseID>, lua=<Lua ID>, digits, state, ware, hacked}, ...}}, or nil and why.
function M.research_modules(ctx)
 local family=M.research_family(ctx)
 return M.research_view(ctx,function()
  local faction=family and family.own_faction and family.own_faction() or 'player'
  local hq_count=tonumber(ctx.C.GetNumHQs(faction)) or 0
  if hq_count<1 then
   return nil,'no_headquarters'
  end
  local hqs=ffi.new('UniverseID[?]',hq_count)
  if (tonumber(ctx.C.GetHQs(hqs,hq_count,faction)) or 0)<1 then
   return nil,'no_headquarters'
  end
  local hq=hqs[0]
  local module_count=tonumber(ctx.C.GetNumResearchModules(hq)) or 0
  if module_count<1 then
   return nil,'no_research_module'
  end
  local buffer=ffi.new('UniverseID[?]',module_count)
  module_count=tonumber(ctx.C.GetResearchModules(buffer,module_count,hq)) or 0
  local modules={}
  for i=0,module_count-1 do
   local digits=ctx.plain(buffer[i])
   local lua=ctx.lua_id(digits)
   local read,production=pcall(ctx.env.GetProductionModuleData,lua)
   production=read and type(production)=='table' and production or {}
   local read_hacked,hacked=pcall(ctx.env.GetComponentData,lua,'ishacked')
   modules[#modules+1]={
    id=ctx.u64(digits),
    lua=lua,
    digits=digits,
    state=tostring(production.state or '?'),
    ware=production.blueprintware,
    progress=production.cycleprogress,
    hacked=read_hacked and hacked==true}
  end
  if #modules==0 then
   return nil,'no_research_module'
  end
  return {hq=hq,modules=modules}
 end)
end

-- What the research lacks at a module: {ware=amount short, ...} as words 'ware:have/need', or nil when nothing.
local function shortfall(ctx,ware,module)
 local parts={}
 for _,resource in ipairs(data(ctx,ware,'resources') or {}) do
  local need=tonumber(resource.amount) or 0
  local have=tonumber(ctx.C.GetAmountOfWareAvailable(resource.ware,module)) or 0
  if have<need then
   parts[#parts+1]=tostring(resource.ware)..':'..have..'/'..need
  end
 end
 return #parts>0 and table.concat(parts,',') or nil
end

-- The wares cheat for the research's resources at the headquarters (MD BotResearchWares).
local function supply(ctx,record,hq,ware)
 record.gives=record.gives+1
 record.wait=0
 ctx.cheat('BotResearchWares',{hq=ctx.lua_id(ctx.plain(hq)),research=ware})
end

-- The mission's own record in ctx.state: its goal, its starts (tries), its wares cheats (gives), the readings it has
-- waited for resources (wait) and since its last start (since).
local function mission_record(ctx)
 local state=ctx.state
 state.research_missions=state.research_missions or {}
 local record=state.research_missions[ctx.mission.id]
 if not record then
  record={tries=0,gives=0,wait=0,since=0}
  state.research_missions[ctx.mission.id]=record
 end
 return record
end

-- The research under way at a module (producing, or waiting for its resources: the cheat again while it waits); nil
-- when no module has it.
local function running(ctx,record,found,now,via)
 for _,module in ipairs(found.modules) do
  if module.ware==now and M.BOT_RESEARCH_RUNNING[module.state] then
   record.started=nil
   if module.state=='producing' then
    return 'research producing '..now..via..' progress='..math.floor(tonumber(module.progress) or 0)
   end
   local short=shortfall(ctx,now,module.id)
   record.wait=record.wait+1
   local again=record.gives==0 or record.wait>=M.BOT_TRY_READINGS
   if short and record.gives<M.BOT_RESEARCH_GIVES and again then
    supply(ctx,record,found.hq,now)
    return 'research waiting '..now..via..' give='..record.gives..' short='..short
   end
   return 'research waiting '..now..via..' short='..tostring(short or 'none')
  end
 end
 return nil
end

-- The research menu's Start on an idle module, inside the inventory family's scope (captured as the button's click).
local function start(ctx,record,family,module,now,via)
 record.tries=record.tries+1
 record.started=now
 record.since=0
 local captured=tonumber(family.captured) or 0
 local refused=tonumber(family.refused) or 0
 family.script_scope('research',function()
  ctx.C.StartResearch(now,module.id)
 end)
 local result='sent'
 if (tonumber(family.captured) or 0)>captured then
  result='captured'
 elseif (tonumber(family.refused) or 0)>refused then
  result='refused'
 end
 return 'research start '..now..via..' module='..module.digits..' try='..record.tries..' '..result
end

-- Not under way: wait for an earlier start, else start it at an idle module (its resources first).
local function begin(ctx,record,found,now,via)
 if record.started==now then
  record.since=record.since+1
  if record.since<M.BOT_TRY_READINGS then
   return 'research started_wait '..now..via..' try='..record.tries
  end
  record.started=nil          -- not applied within a few readings: the next try, at the next idle module
 end
 if not (ctx.env.IsKnownItem and ctx.env.IsKnownItem('researchables',now)) then
  return 'research not_listed '..now..via
 end
 local idle={}
 local busy={}
 for _,module in ipairs(found.modules) do
  if module.state=='empty' and not module.hacked then
   idle[#idle+1]=module
  else
   busy[#busy+1]=tostring(module.ware or module.state)
  end
 end
 if #idle==0 then
  return 'research busy '..now..via..' modules='..table.concat(busy,',')
 end
 if record.tries>=M.BOT_RESEARCH_TRIES then
  return 'research gave_up '..now..via..' tries='..record.tries
 end
 local family=M.research_family(ctx)
 if not (family and family.script_scope) then
  return 'research no_inventory_family '..now..via   -- StartResearch outside the family's scope is no captured call
 end
 local module=idle[(record.tries%#idle)+1]
 -- the resources first (a person gathers them before pressing Start): the cheat, the start at the next reading
 local short=shortfall(ctx,now,module.id)
 if short and record.gives==0 then
  supply(ctx,record,found.hq,now)
  return 'research supply '..now..via..' give='..record.gives..' short='..short
 end
 return start(ctx,record,family,module,now,via)
end

M.rule{name='research',order=80,
 when=function(ctx)
  if ctx.objective_type=='research' then
   return true
  end
  -- no objective type read: an objective whose text names a known research, once research is open at a headquarters
  if (ctx.objective_type or '')=='' and tostring(ctx.text or '')~='' then
   local ok,named=pcall(function()
    return M.research_modules(ctx)~=nil and M.research_named(ctx,M.research_list(ctx))~=nil
   end)
   return ok and named==true
  end
  return false
 end,
 act=function(ctx)
  local record=mission_record(ctx)
  local found,why=M.research_modules(ctx)
  if not found then
   return 'research '..why      -- research not open yet (no headquarters, or none with a research module): wait
  end
  local list=M.research_list(ctx)
  local goal=M.research_named(ctx,list) or record.goal or M.research_any(ctx,list)
  if not goal then
   return 'research nothing_available known='..#list
  end
  record.goal=goal
  if researched(ctx,goal) then
   return 'research done '..goal
  end
  local now=M.research_next(ctx,goal)
  if not now then
   return 'research locked '..goal
  end
  local via=now~=goal and ' for='..goal or ''
  return running(ctx,record,found,now,via) or begin(ctx,record,found,now,via)
 end}
