-- Station building, part 1 of 3 (rules of the mission bot, tools/dev/native_gate_mission_bot.lua; part 2 is
-- native_gate_bot_build_plan.lua, the station the briefing asks for and a plan of modules for it; part 3 is
-- native_gate_bot_build_station.lua, the rule that has it built).
--
-- A mission that wants a station (GM_BuildStation, the war guilds' Construct Defence threads, plots that build) has
-- two parts a person plays in the map and the station menus (md RML_ClaimPlot, RML_BuildStation):
--   1. "Buy plot ... (X x Y x Z km)": an objective on a sector, its guidance at the place. A person flies there, opens
--      the map's plot mode, places a plot of at least that size inside the marked circle and buys the licence. X4
--      counts the plot when its licence is paid (event_player_paid_build_plot_changed).
--   2. the station's requirements, objectives on the plot (part 3).
-- This file holds what both rules read and rule build_plot (order 80: before the hunt at 90 and the guidance flight
-- of rule place at 100, which would only fly there; an objective at a sector whose text ends in the plot size). It
-- flies the guidance (ctx.fly_guidance) and, once the autopilot has stood at the place for M.BOT_BUILD_ARRIVED
-- readings, places a plot as the map's plot mode does: ReserveBuildPlot in the ship's sector, each side the size asked
-- or M.BOT_BUILD_PLOT_MIN_KM (room for the plan), its face M.BOT_BUILD_PLOT_ASIDE beside the ship (the modules would
-- be built around the ship otherwise). Once the plot exists (the build family's apply names it:
-- tools.build.session.plots), the map's "Buy licence" (MapMenu.buttonBuyPlot): the licence fee to the sector's
-- control station and PayBuildPlotSize, in that button's commit scope. When the objective stays after the licence,
-- the next plot goes on another side of the ship (M.BOT_BUILD_CLAIM_TRIES plots at most).
--
-- Lockstep: every world-changing call is one the build family captures and every client applies at the same tick
-- (src/native/engine/presentation/ui/menus/ui_build.h uibuild_claims: ReserveBuildPlot, PayBuildPlotSize; TransferPlayerMoneyTo as
-- a record of a commit scope of native_gate_ui_build_core.lua), the bot's own guidance autopilot, or the Wallet cheat
-- for credits short of the fee (a person's UI event, K.GLOBALS AddUITriggeredEvent). Everything else is read. Without
-- the build family (no tools.build) nothing is placed: the row says build_off.
-- State: ctx.state.build_mission, ctx.state.build (this mission's claim and stations, M.build_state).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.BOT_BUILD_SET='factory'           -- the module set of a new plot (the only one the map's plot mode offers a person)
M.BOT_BUILD_PLOT_MIN_KM=10          -- km: each side of a plot at least this, room for the plan's grid of modules
M.BOT_BUILD_PLOT_MAX_KM=20          -- km: the longest side the map's plot mode allows
M.BOT_BUILD_PLOT_ASIDE=1000         -- metres between the plot's face and the ship that placed it
M.BOT_BUILD_ARRIVED=3               -- readings the guidance autopilot has stood still before the plot is placed
M.BOT_BUILD_APPLY_WAIT=5            -- readings for a new plot to appear (the build family applies it ticks later)
M.BOT_BUILD_CLAIM_WAIT=8            -- readings after the licence for the claim objective to move on
M.BOT_BUILD_CLAIM_TRIES=3           -- plots at most for one claim objective
M.BOT_BUILD_MONEY_SPARE=1000000     -- credits the Wallet cheat gives beyond a shortfall
M.BOT_BUILD_METRES_PER_KM=1000
M.BOT_BUILD_SIZE_TEXT={30004,2011}  -- RML_ClaimPlot's size suffix of the claim objective: "($X$ x $Y$ x $Z$ km)"
-- The side of the ship each try puts its plot on (sector axes); an earlier plot stays where it is.
M.BOT_BUILD_PLOT_SIDES={{x=1,z=0},{x=-1,z=0},{x=0,z=1}}

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'typedef struct { float x; float y; float z; } Coord3D;',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'UniverseID ReserveBuildPlot(UniverseID sectorid, const char* factionid, const char* set, UIPosRot location, float x, float y, float z);',
  'int64_t GetBuildPlotPrice(UniverseID sectorid, UIPosRot location, float x, float y, float z, const char* factionid);',
  'int64_t GetBuildPlotPayment(UniverseID stationid, bool* positionchanged);',
  'Coord3D GetBuildPlotSize(UniverseID stationid);',
  'Coord3D GetBuildPlotCenterOffset(UniverseID stationid);',
  'void PayBuildPlotSize(UniverseID stationid, Coord3D plotsize, Coord3D plotcenter);',
  'UniverseID GetSectorControlStation(UniverseID sectorid);'}) do
 pcall(ffi.cdef,line)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the build rules share.

-- This mission's build state: the claim of rule build_plot, the plot it bought, the stations rule build_station
-- works on (a new mission begins it again).
function M.build_state(ctx)
 local state=ctx.state
 if state.build_mission~=ctx.mission.id then
  state.build_mission=ctx.mission.id
  state.build={claim={tries=0,arrived=0,phase='fly'},plot=nil,sites={}}
 end
 return state.build
end

-- The build family's session and script tools (the probe's tools.build), or nil when the family is not armed.
function M.build_family(ctx)
 local build=ctx.tools.build
 if type(build)~='table' or type(build.session)~='table' or type(build.script)~='function' then
  return nil
 end
 return build
end

-- A script op of the build core (native_gate_ui_build_core.lua K.script: plan, hire ...) for runtime IDs: the op
-- reads its saved IDs through these tools, which take the runtime ID's digits (as the bot's docking flight reads its
-- station).
function M.build_op(ctx,entry)
 local build=M.build_family(ctx)
 local proxy=setmetatable({},{__index=build.tools})
 proxy.saved_id=function(id)
  return ctx.env.ConvertStringTo64Bit(ctx.plain(id))
 end
 proxy.saved_lua=function(id)
  return ctx.lua_id(id)
 end
 local compiled=build.script({entry},0,proxy)
 return compiled[0][1].call(build.session)
end

-- Calls of a stock menu button inside that button's commit scope of the build core: its money calls join the batch
-- of the button's build calls (native_gate_ui_build_core.lua S.with_scope; the scope's name is the button's).
function M.build_scope(ctx,name,calls)
 local build=M.build_family(ctx)
 return build.session.with_scope(name,calls)
end

-- A game text by its page and id ({page, id}), read at run time (no game text in the repository); nil when unknown.
function M.build_text(ctx,ref)
 local read=ctx.env.ReadText
 if type(read)~='function' then
  return nil
 end
 local ok,text=pcall(read,ref[1],ref[2])
 if ok and type(text)=='string' and text~='' then
  return text
 end
 return nil
end

-- Whether one of the mission's type words is a build word (missiontype.build reads 'build').
function M.build_words(ctx)
 for word in pairs(ctx.words or {}) do
  if tostring(word):find('build',1,true) then
   return true
  end
 end
 return false
end

-- A read that may fail (a function the game lacks: indexing ffi.C raises then too; a component gone): the first
-- answer of object[name](...), or nil.
function M.build_read(object,name,...)
 local ok,value=pcall(function(...)
  return object[name](...)
 end,...)
 if ok then
  return value
 end
 return nil
end

-- A world-changing call of a stock UI entry (one the families capture): true, or false and why it could not be made
-- (nothing was captured then).
function M.build_call(object,name,...)
 local ok,why=pcall(function(...)
  return object[name](...)
 end,...)
 if ok then
  return true
 end
 return false,tostring(why):sub(1,60)
end

-- A number of a read (cdata, a Lua number or nothing): a Lua number, 0 for nothing.
function M.build_number(value)
 return tonumber(value) or 0
end

-- The words of a list, separated by commas ('-' for none), for a row.
function M.build_list(items)
 if #items==0 then
  return '-'
 end
 return table.concat(items,',')
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The plot's size from the claim objective's text.

-- The three numbers of the text's last bracket, as the text shows them, or nil when it holds not three.
local function size_numbers(text)
 local bracket=tostring(text or ''):match('(%b())%s*$')
 if not bracket then
  return nil
 end
 local numbers={}
 for number in bracket:gmatch('%d+%.?%d*') do
  numbers[#numbers+1]=number
 end
 if #numbers~=3 then
  return nil
 end
 return numbers,bracket
end

-- The plot size an objective asks for ({x, y, z} in km) when its text ends in RML_ClaimPlot's size suffix (the
-- suffix's text with the numbers put in, compared whole); nil otherwise. Without the game's text the suffix's three
-- numbers count only in a mission of the build type.
function M.build_plot_size(ctx,text)
 local numbers,bracket=size_numbers(text)
 if not numbers then
  return nil
 end
 local template=M.build_text(ctx,M.BOT_BUILD_SIZE_TEXT)
 if template then
  local expected=template:gsub('%$X%$',numbers[1])
  expected=expected:gsub('%$Y%$',numbers[2])
  expected=expected:gsub('%$Z%$',numbers[3])
  if expected~=bracket then
   return nil
  end
 elseif not M.build_words(ctx) then
  return nil
 end
 return {x=tonumber(numbers[1]),y=tonumber(numbers[2]),z=tonumber(numbers[3])}
end

-- The plot to place for a size asked (km): each side at least M.BOT_BUILD_PLOT_MIN_KM, whole km, at most
-- M.BOT_BUILD_PLOT_MAX_KM unless more is asked; in metres, as ReserveBuildPlot takes them.
function M.build_plot_metres(size)
 local function side(km)
  local wanted=math.max(math.ceil(km),M.BOT_BUILD_PLOT_MIN_KM)
  if km<=M.BOT_BUILD_PLOT_MAX_KM then
   wanted=math.min(wanted,M.BOT_BUILD_PLOT_MAX_KM)
  end
  return wanted*M.BOT_BUILD_METRES_PER_KM
 end
 return {x=side(size.x),y=side(size.y),z=side(size.z)}
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Rule build_plot: fly to the place, place the plot, buy its licence.

-- This slot's newest plot as the build family's apply named it, when it is not the one there was before the reserve.
function M.build_new_plot(ctx,claim)
 local plots=M.build_family(ctx).session.plots
 local slot=ctx.tools.own_slot or 1
 local plot=type(plots)=='table' and plots[slot] or nil
 if plot and tostring(plot)~='0' and plot~=claim.before then
  return tostring(plot)
 end
 return nil
end

-- The plot's licence as the map reads it for "Buy licence" (Helper.getPlotData, menu.plotModeUpdatePrice): the
-- price still to pay for its size where it stands, the sector's control station that is paid, the size and centre.
function M.build_licence(ctx,plot)
 local C=ctx.C
 local id=ctx.u64(plot)
 local sector=C.GetContextByClass(id,'sector',false)
 local size=C.GetBuildPlotSize(id)
 local position=C.GetObjectPositionInSector(id)
 local owner=ctx.env.GetComponentData(ctx.lua_id(plot),'owner')
 local moved=ffi.new('bool[1]',0)
 local paid=M.build_number(C.GetBuildPlotPayment(id,moved))
 local full=M.build_number(C.GetBuildPlotPrice(sector,position,size.x,size.y,size.z,tostring(owner or 'player')))
 return {id=id,price=math.max(0,full-paid),control=C.GetSectorControlStation(sector),size=size,
  center=C.GetBuildPlotCenterOffset(id)}
end

-- "Buy licence" for the new plot: the fee to the control station and the paid size, one commit scope; credits short
-- of the fee come first from the Wallet cheat (the licence follows at the next reading).
local function claim_licence(ctx,claim,plot)
 local read,licence=pcall(M.build_licence,ctx,plot)
 if not read then
  return 'build plot licence_unread plot='..plot
 end
 local money=M.build_number(ctx.env.GetPlayerMoney())
 if licence.price>money then
  local credits=licence.price-money+M.BOT_BUILD_MONEY_SPARE
  ctx.cheat('Wallet',{credits=credits})
  return 'build plot wallet credits='..string.format('%.0f',credits)..' plot='..plot
 end
 local control=ctx.plain(licence.control)
 local bought,why=pcall(M.build_scope,ctx,'MapMenu.buttonBuyPlot',function()
  if licence.price>0 and control~='0' then
   ctx.env.TransferPlayerMoneyTo(licence.price,ctx.env.ConvertStringTo64Bit(control))
  end
  ctx.C.PayBuildPlotSize(licence.id,licence.size,licence.center)
 end)
 if not bought then
  return 'build plot licence_error plot='..plot..' '..tostring(why):sub(1,60)
 end
 claim.phase='paid'
 claim.since=ctx.readings
 M.build_state(ctx).plot=plot
 return 'build plot licence plot='..plot..' price='..string.format('%.0f',licence.price)..' to='..control
end

-- The plot as the map's plot mode places it: in the ship's sector, beside the ship on this try's side.
local function claim_reserve(ctx,claim)
 local C=ctx.C
 local sector=M.build_read(C,'GetContextByClass',ctx.ship,'sector',false)
 if sector==nil or ctx.plain(sector)~=ctx.target_id then
  claim.arrived=0
  return 'build plot not_in_sector'
 end
 local position=M.build_read(C,'GetObjectPositionInSector',ctx.ship)
 if position==nil then
  return 'build plot no_position'
 end
 local size=M.build_plot_metres(ctx.build_size)
 local sides=M.BOT_BUILD_PLOT_SIDES
 local side=sides[(claim.tries%#sides)+1]
 local location=ffi.new('UIPosRot')
 location.x=position.x+side.x*(size.x/2+M.BOT_BUILD_PLOT_ASIDE)
 location.y=position.y
 location.z=position.z+side.z*(size.z/2+M.BOT_BUILD_PLOT_ASIDE)
 local plots=M.build_family(ctx).session.plots
 claim.before=type(plots)=='table' and plots[ctx.tools.own_slot or 1] or nil
 claim.tries=claim.tries+1
 claim.since=ctx.readings
 -- the map's click in plot mode; in a session the plot appears at the apply (the call answers 0 here)
 local reserved,why=M.build_call(C,'ReserveBuildPlot',sector,'player',M.BOT_BUILD_SET,location,size.x,size.y,size.z)
 if not reserved then
  return 'build plot reserve_error try='..claim.tries..' '..why
 end
 claim.phase='apply'
 local metres=M.BOT_BUILD_METRES_PER_KM
 local sides_km=string.format('%dx%dx%dkm',size.x/metres,size.y/metres,size.z/metres)
 local place=string.format('%.0f,%.0f,%.0f',location.x,location.y,location.z)
 return 'build plot reserve '..sides_km..' at='..place..' try='..claim.tries
end

-- The guidance flight to the place; the plot once the autopilot has stood there M.BOT_BUILD_ARRIVED readings.
local function claim_fly(ctx,claim)
 if claim.tries>=M.BOT_BUILD_CLAIM_TRIES then
  return 'build plot gave_up tries='..claim.tries
 end
 local flight=ctx.fly_guidance(ctx.text,false)
 if flight~='guidance arrived' then
  claim.arrived=0
  return 'build plot '..flight
 end
 claim.arrived=claim.arrived+1
 if claim.arrived<M.BOT_BUILD_ARRIVED then
  return 'build plot '..flight..' '..claim.arrived
 end
 return claim_reserve(ctx,claim)
end

-- Reserved: the licence once the plot exists; the place again when none came.
local function claim_apply(ctx,claim)
 local plot=M.build_new_plot(ctx,claim)
 if plot then
  return claim_licence(ctx,claim,plot)
 end
 if ctx.readings-claim.since>=M.BOT_BUILD_APPLY_WAIT then
  claim.phase='fly'
  claim.arrived=0
  return 'build plot no_plot try='..claim.tries
 end
 return 'build plot wait_plot'
end

-- Paid: X4 counts the plot and the objective moves on; while it stays, the next try.
local function claim_paid(ctx,claim)
 if ctx.readings-claim.since>=M.BOT_BUILD_CLAIM_WAIT then
  claim.phase='fly'
  claim.arrived=0
  return 'build plot not_counted try='..claim.tries
 end
 return 'build plot wait_count plot='..tostring(M.build_state(ctx).plot)
end

function M.build_claim(ctx)
 ctx.guns(false)
 if not M.build_family(ctx) then
  return 'build plot build_off '..ctx.fly_guidance(ctx.text,false)
 end
 local claim=M.build_state(ctx).claim
 if claim.phase=='apply' then
  return claim_apply(ctx,claim)
 end
 if claim.phase=='paid' then
  return claim_paid(ctx,claim)
 end
 return claim_fly(ctx,claim)
end

M.rule{name='build_plot',order=80,
 when=function(ctx)
  if not (ctx.has_ship and ctx.kind=='place' and ctx.class=='sector') then
   return false
  end
  ctx.build_size=M.build_plot_size(ctx,ctx.text)
  return ctx.build_size~=nil
 end,
 act=function(ctx)
  return M.build_claim(ctx)
 end}
