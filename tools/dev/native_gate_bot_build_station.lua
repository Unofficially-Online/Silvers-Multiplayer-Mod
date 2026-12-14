-- Station building, part 3 of 3 (with native_gate_bot_build.lua and native_gate_bot_build_plan.lua): rule
-- build_station, order 250 (after undock at 200, which takes the ship out of a station it is docked at; before the
-- approach at 300, which would only fly to the plot and wait: a person builds from the map wherever the ship is).
-- Its objective: a station of the player's that is empty (no module standing, planned or under construction) in a
-- mission of the build type, or the plot rule build_plot bought, or one this rule works on already; the briefing
-- names what it must hold (M.build_requirements). A step per reading, as a person does it in the station menu and
-- the map:
--   plan     the modules (M.build_compose at the places of M.build_places) through the build core's op 'plan' (the
--            station menu's confirm, a record the build family replays on every client: native_gate_ui_build_core.lua
--            K.script, presentation/ui/menus/ui_construct.h), after the station's equipment level for new modules
--            (SetStationModuleLoadoutLevel, the menu's dropdown) when turrets or shields are asked. A plan that has
--            not landed after M.BOT_BUILD_PLAN_WAIT readings (refused at the capture, or no valid task at the apply)
--            is tried again at the next grid pitch (M.BOT_BUILD_PITCHES).
--   budget   the build storage's money up to the construction's estimate (the station menu's "set to estimate",
--            StationConfigurationMenu.buttonSetMoneyToEstimate: TransferPlayerMoneyTo in that button's commit scope).
--   builder  the construction vessel the map's "Assign or hire a Builder" offers (MapMenu selectCV: purpose build, not
--            busy, no enemy; the player's own first, then the station's sector, its cluster, anywhere; known ones
--            first) through the build core's op 'hire' (the fee, RemoveAllOrders, CreateDeployToStationOrder,
--            SetOrderParam, EnableOrder: the build and order families). One that is not assigned after
--            M.BOT_BUILD_HIRE_WAIT readings is passed over for the next.
--   wares    the cheat BotBuildWares (tools/dev/native_gate_bot_build.xml: the building material the construction
--            still misses, into its build storage; wares, as the user allows) every M.BOT_BUILD_WARES_EVERY readings.
--   wait     the builder builds module by module; the objective counts them.
-- Credits short of a fee or the budget come from the Wallet cheat. The row: build station <what was done> ...
-- built=<modules built>/<planned> builders=<assigned>. Not taken: a station with modules this rule did not plan (its
-- plan would replace them: the op's plan text holds no existing entries), a station of another owner.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_BUILD_PLAN_WAIT=4             -- readings after a plan before it counts as refused (its apply comes ticks later)
-- metres between the modules' places, one plan try each: then more room between them, then more to the plot's faces
-- (in a 10 km plot each keeps the 3 x 3 x 3 grid)
M.BOT_BUILD_PITCHES={3000,3500,2500}
M.BOT_BUILD_LOADOUT_LEVEL=1.0       -- the station's equipment level for new modules (the station menu's "high")
M.BOT_BUILD_BUDGET_TRIES=5          -- readings that look for the construction's estimate before the budget is left
-- readings after a hire before the builder counts as not coming (its order assigns it at its start, before the flight:
-- aiscripts/order.build.deploy.xml assign_construction_vessel; a far ship's script may run a while later)
M.BOT_BUILD_HIRE_WAIT=15
M.BOT_BUILD_SEARCH_AGAIN=15         -- readings between two searches when no builder was found
M.BOT_BUILD_WARES_EVERY=15          -- readings between two building-material cheats
M.BOT_BUILD_FAR=1e12                -- metres: the distance of a builder in another sector (sorted after the near ones)
-- The factions whose construction vessels the map lists for hire, the player's first (its own cost no fee).
M.BOT_BUILD_FACTIONS={'player','argon','antigone','hatikvah','paranid','holyorder','alliance','teladi','ministry',
 'scaleplate','split','freesplit','fallensplit','court','terran','pioneers','boron','trinity','kaori','buccaneers',
 'loanshark','smuggler','scavenger','yaki'}

for _,line in ipairs({
  'uint32_t GetNumStationModules(UniverseID stationid, bool includeconstructions, bool includewrecks);',
  'size_t GetNumPlannedStationModules(UniverseID defensibleid, bool includeall);',
  'uint32_t GetNumBuildTasks(UniverseID containerid, UniverseID buildmoduleid, bool isinprogress, bool includeupgrade);',
  'uint32_t GetNumAssignedConstructionVessels(UniverseID containerid);',
  'bool IsBuilderBusy(UniverseID shipid);',
  'bool IsKnownToPlayer(UniverseID componentid);',
  'int64_t GetBuilderHiringFee(void);',
  'uint32_t GetNumAllFactionShips(const char* factionid);',
  'uint32_t GetAllFactionShips(UniverseID* result, uint32_t resultlen, const char* factionid);',
  'void SetStationModuleLoadoutLevel(UniverseID stationid, float value);'}) do
 pcall(ffi.cdef,line)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The station.

-- What a station holds and has assigned now (read only): modules built, standing (with those under construction),
-- planned; build tasks; construction vessels; its build storage.
function M.build_look(ctx,station)
 local C=ctx.C
 local look={}
 look.built=M.build_number(M.build_read(C,'GetNumStationModules',station,false,false))
 look.standing=M.build_number(M.build_read(C,'GetNumStationModules',station,true,false))
 look.planned=M.build_number(M.build_read(C,'GetNumPlannedStationModules',station,true))
 local running=M.build_number(M.build_read(C,'GetNumBuildTasks',station,0,true,false))
 local waiting=M.build_number(M.build_read(C,'GetNumBuildTasks',station,0,false,false))
 look.tasks=running+waiting
 look.storage=M.build_read(ctx.env,'GetComponentData',ctx.lua_id(station),'buildstorage')
 look.builders=M.build_number(M.build_read(C,'GetNumAssignedConstructionVessels',station))
 if look.storage then
  look.storage_id=ctx.plain(ctx.env.ConvertIDTo64Bit(look.storage))
  local at_storage=M.build_number(M.build_read(C,'GetNumAssignedConstructionVessels',ctx.u64(look.storage_id)))
  look.builders=math.max(look.builders,at_storage)
 end
 look.empty=look.standing==0 and look.planned==0 and look.tasks==0
 return look
end

-- This rule's record of a station: its plan tries, budget, builders asked, cheats.
function M.build_site(ctx,station)
 local sites=M.build_state(ctx).sites
 if not sites[station] then
  sites[station]={plan={tries=0},budget={tries=0},hire={tried={}},wares_at=nil}
 end
 return sites[station]
end

-- The plot's size and centre offset (metres, the station's frame), a cube of the least plot side when unread.
local function plot_box(ctx,station)
 local least=M.BOT_BUILD_PLOT_MIN_KM*M.BOT_BUILD_METRES_PER_KM
 local size=M.build_read(ctx.C,'GetBuildPlotSize',station)
 local center=M.build_read(ctx.C,'GetBuildPlotCenterOffset',station)
 if size==nil or M.build_number(size.x)<=0 then
  size={x=least,y=least,z=least}
 end
 if center==nil then
  center={x=0,y=0,z=0}
 end
 return {x=size.x,y=size.y,z=size.z},{x=center.x,y=center.y,z=center.z}
end

-- The station's module set (its first, as the map's plot data reads it), the plots' default without one.
local function module_set(ctx)
 local sets=M.build_read(ctx.env,'GetComponentData',ctx.target_lua,'modulesets')
 if type(sets)=='table' and type(sets[1])=='string' and sets[1]~='' then
  return sets[1]
 end
 return M.BOT_BUILD_SET
end

-- Credits for a payment: true when the player has them, else the Wallet cheat is raised for the shortfall.
local function afford(ctx,price)
 local money=M.build_number(ctx.env.GetPlayerMoney())
 if price<=money then
  return true
 end
 ctx.cheat('Wallet',{credits=price-money+M.BOT_BUILD_MONEY_SPARE})
 return false
end

-- ---------------------------------------------------------------------------------------------------------------------
-- plan

-- A plan try: the modules at the places of this try's pitch, through the build core's op 'plan'.
local function send_plan(ctx,plan,composed)
 plan.tries=plan.tries+1
 local pitch=M.BOT_BUILD_PITCHES[plan.tries]
 local size,center=plot_box(ctx,ctx.target)
 local places=M.build_places(size,center,pitch,#composed.modules)
 local spec,held=M.build_spec(composed.modules,places)
 local parts={'build station plan modules='..held..'/'..#composed.modules,'pitch='..pitch,'try='..plan.tries}
 if #composed.equipment>0 then
  -- the menu's dropdown before the modules are added: whether X4 fits the modules' turrets and shields from it
  -- when the plan carries no loadout is to be seen live (presentation/ui/menus/ui_construct.h writes no loadout for a text plan)
  local levelled=M.build_call(ctx.C,'SetStationModuleLoadoutLevel',ctx.target,M.BOT_BUILD_LOADOUT_LEVEL)
  parts[#parts+1]='loadout='..(levelled and M.BOT_BUILD_LOADOUT_LEVEL or 'error')..':'..M.build_list(composed.equipment)
 end
 local ok,result=pcall(M.build_op,ctx,{0,'plan',ctx.target_id,spec})
 plan.result=ok and tostring(result) or 'error:'..tostring(result):sub(1,60)
 plan.sent=true
 plan.since=ctx.readings
 parts[#parts+1]='result='..plan.result
 parts[#parts+1]='missing='..M.build_list(composed.missing)
 return table.concat(parts,' ')
end

-- The station is empty: a plan, or the wait for the one sent; the next pitch when it did not land.
function M.build_plan_step(ctx,site)
 local plan=site.plan
 if plan.sent then
  if ctx.readings-plan.since<M.BOT_BUILD_PLAN_WAIT then
   return 'build station plan_wait try='..plan.tries
  end
  plan.sent=false
 end
 if plan.tries>=#M.BOT_BUILD_PITCHES then
  return 'build station plan_gave_up tries='..plan.tries..' last='..tostring(plan.result)
 end
 local requirements=ctx.build_requirements or M.build_requirements(ctx)
 local composed=M.build_compose(ctx,requirements,module_set(ctx))
 if #composed.modules==0 then
  local missing=M.build_list(composed.missing)
  return 'build station no_modules missing='..missing..' equipment='..M.build_list(composed.equipment)
 end
 return send_plan(ctx,plan,composed)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- budget

-- The station menu's "set to estimate": the build storage's money up to what the construction is estimated to want.
local function budget_step(ctx,site,look)
 local budget=site.budget
 if budget.done then
  return nil
 end
 if not look.storage then
  return 'budget no_storage'
 end
 local storage=ctx.lua_id(look.storage_id)
 local money=M.build_number(M.build_read(ctx.env,'GetComponentData',storage,'money'))
 local wanted=M.build_number(M.build_read(ctx.env,'GetComponentData',storage,'wantedmoney'))
 local amount=math.floor(wanted-money)
 if amount<=0 then
  budget.tries=budget.tries+1
  if budget.tries>=M.BOT_BUILD_BUDGET_TRIES then
   budget.done=true
   return 'budget none'
  end
  return 'budget no_estimate'
 end
 if not afford(ctx,amount) then
  return 'budget wallet'
 end
 local paid,why=pcall(M.build_scope,ctx,'StationConfigurationMenu.buttonSetMoneyToEstimate',function()
  ctx.env.TransferPlayerMoneyTo(amount,ctx.env.ConvertStringTo64Bit(look.storage_id))
 end)
 if not paid then
  return 'budget error '..tostring(why):sub(1,60)
 end
 budget.done=true
 return 'budget='..amount
end

-- ---------------------------------------------------------------------------------------------------------------------
-- builder

-- A construction vessel the map would offer for hire, or nil: {digits, own, known, distance}.
local function builder_of(ctx,object,station,tried)
 local env=ctx.env
 local digits=ctx.plain(env.ConvertIDTo64Bit(object))
 if tried[digits] then
  return nil
 end
 local id=ctx.u64(digits)
 if M.build_read(ctx.C,'IsComponentClass',id,'ship')~=true then
  return nil
 end
 if M.build_read(env,'GetComponentData',object,'primarypurpose')~='build' then
  return nil
 end
 if M.build_read(ctx.C,'IsBuilderBusy',id)==true then
  return nil
 end
 if M.build_read(env,'GetComponentData',object,'isreallyenemy')==true then
  return nil
 end
 local own=M.build_read(env,'GetComponentData',object,'isplayerowned')==true
 local known=own or M.build_read(ctx.C,'IsKnownToPlayer',id)==true
 local distance=M.build_read(ctx.C,'GetDistanceBetween',station,id)
 if distance==nil or distance<0 then
  distance=M.BOT_BUILD_FAR
 end
 return {digits=digits,own=own,known=known,distance=distance}
end

-- The factions to look at: the player's own (the owner of its ship: in factions mode its slot's faction) first.
local function factions_of(ctx)
 local list={}
 local seen={}
 local function add(faction)
  if type(faction)=='string' and not seen[faction] then
   seen[faction]=true
   list[#list+1]=faction
  end
 end
 add(M.build_read(ctx.env,'GetComponentData',ctx.lua_id(ctx.ship),'owner'))
 for _,faction in ipairs(M.BOT_BUILD_FACTIONS) do
  add(faction)
 end
 return list
end

-- Every faction's objects in a space (a sector or a cluster) as the map's property lists read them.
local function objects_in(ctx,space)
 local objects={}
 for _,faction in ipairs(factions_of(ctx)) do
  local found=M.build_read(ctx.env,'GetContainedObjectsByOwner',faction,space)
  for _,object in ipairs(type(found)=='table' and found or {}) do
   objects[#objects+1]=object
  end
 end
 return objects
end

-- Every faction's ships anywhere (the galaxy), when no space nearer had a builder.
local function ships_anywhere(ctx)
 local objects={}
 for _,faction in ipairs(factions_of(ctx)) do
  local count=M.build_number(M.build_read(ctx.C,'GetNumAllFactionShips',faction))
  if count>0 then
   local buffer=ffi.new('UniverseID[?]',count)
   local filled=M.build_number(M.build_read(ctx.C,'GetAllFactionShips',buffer,count,faction))
   for index=0,math.min(filled,count)-1 do
    objects[#objects+1]=ctx.lua_id(buffer[index])
   end
  end
 end
 return objects
end

local function better(first,second)
 if first.own~=second.own then
  return first.own
 end
 if first.known~=second.known then
  return first.known
 end
 if first.distance~=second.distance then
  return first.distance<second.distance
 end
 return first.digits<second.digits
end

-- The construction vessel to hire for a station: in its sector, else its cluster, else anywhere.
function M.build_find_builder(ctx,station,tried)
 local spaces={}
 spaces[1]=M.build_read(ctx.env,'GetComponentData',ctx.lua_id(station),'sectorid')
 spaces[2]=M.build_read(ctx.env,'GetComponentData',ctx.lua_id(station),'clusterid')
 for level=1,3 do
  local objects
  if level==3 then
   objects=ships_anywhere(ctx)
  elseif spaces[level]~=nil then
   objects=objects_in(ctx,spaces[level])
  else
   objects={}
  end
  local found={}
  for _,object in ipairs(objects) do
   local builder=builder_of(ctx,object,ctx.u64(station),tried)
   if builder then
    found[#found+1]=builder
   end
  end
  if #found>0 then
   table.sort(found,better)
   return found[1]
  end
 end
 return nil
end

-- A builder for the station: the hire (the build core's op 'hire'), the wait for it to be assigned, the next one.
local function builder_step(ctx,site,look)
 local hire=site.hire
 if look.builders>0 then
  return 'builders='..look.builders
 end
 if hire.builder and ctx.readings-hire.since<M.BOT_BUILD_HIRE_WAIT then
  return 'hire_wait builder='..hire.builder
 end
 if hire.builder then
  hire.tried[hire.builder]=true
  hire.builder=nil
 end
 -- a search that found nobody is made again only after a while (the galaxy's ships are many)
 if hire.none_at and ctx.readings-hire.none_at<M.BOT_BUILD_SEARCH_AGAIN then
  return 'no_builder'
 end
 local builder=M.build_find_builder(ctx,ctx.target_id,hire.tried)
 if not builder then
  hire.none_at=ctx.readings
  return 'no_builder'
 end
 hire.none_at=nil
 if not builder.own then
  local fee=M.build_number(M.build_read(ctx.C,'GetBuilderHiringFee'))
  if not afford(ctx,fee) then
   return 'hire wallet builder='..builder.digits
  end
 end
 local ok,result=pcall(M.build_op,ctx,{0,'hire',builder.digits,ctx.target_id})
 hire.builder=builder.digits
 hire.since=ctx.readings
 local whose=builder.own and 'own' or 'hired'
 return 'hire builder='..builder.digits..' '..whose..' known='..tostring(builder.known)..' result='..
  (ok and tostring(result) or 'error:'..tostring(result):sub(1,60))
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

-- The building material cheat, every M.BOT_BUILD_WARES_EVERY readings once the plan has landed.
local function wares_step(ctx,site)
 if site.wares_at and ctx.readings-site.wares_at<M.BOT_BUILD_WARES_EVERY then
  return nil
 end
 site.wares_at=ctx.readings
 ctx.cheat('BotBuildWares',{station=ctx.lua_id(ctx.target_id)})
 return 'wares'
end

function M.build_station(ctx)
 ctx.settle()
 if not M.build_family(ctx) then
  return 'build station build_off'
 end
 local site=M.build_site(ctx,ctx.target_id)
 local look=ctx.build_look or M.build_look(ctx,ctx.target)
 if look.empty then
  return M.build_plan_step(ctx,site)
 end
 local parts={'build station'}
 local budget=budget_step(ctx,site,look)
 if budget then
  parts[#parts+1]=budget
 end
 parts[#parts+1]=builder_step(ctx,site,look)
 local wares=wares_step(ctx,site)
 if wares then
  parts[#parts+1]=wares
 end
 parts[#parts+1]='built='..look.built..'/'..math.max(look.planned,look.standing)
 return table.concat(parts,' ')
end

M.rule{name='build_station',order=250,
 when=function(ctx)
  if ctx.kind~='object' or ctx.class~='station' or ctx.fight or type(ctx.mission)~='table' then
   return false
  end
  local state=M.build_state(ctx)
  if state.sites[ctx.target_id] then
   return true
  end
  if state.plot~=ctx.target_id and not M.build_words(ctx) then
   return false
  end
  if M.build_read(ctx.env,'GetComponentData',ctx.target_lua,'isplayerowned')~=true then
   return false
  end
  ctx.build_look=M.build_look(ctx,ctx.target)
  if not ctx.build_look.empty then
   return false
  end
  ctx.build_requirements=M.build_requirements(ctx)
  return ctx.build_requirements.count>0
 end,
 act=function(ctx)
  return M.build_station(ctx)
 end}
