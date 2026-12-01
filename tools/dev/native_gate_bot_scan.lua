-- The scans (rules and a reader of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog scan_upgrade, playbooks
-- gm:GM_Scan:1 and plot:story_hq_discovery). What a person does for a scan objective, read from X4's objective type
-- (the objective reader, ctx.objective_type) rather than the mission's type words alone, never firing at the target:
--   reader scan          20  after the objective reader: ctx.scan_objective (X4's active objective is a scan, or X4 names
--                            none and the mission is an intelligence/scan one), ctx.scan_leak (the objective's target is
--                            a signal leak), ctx.scan_unlock_fails (a repair mission: GM_RepairSignalLeaks fails when one
--                            of its leaks is unlocked, the suit's repair laser is its way), ctx.scan_leak_distance
--   rule scan_any        95  a scan objective at no object (GM_Scan's "scan any ship that carries <ware>", sub-kind D:
--                            the target is a sector, then none): before the place rule, which would launch deployables
--                            (intelligence is a deploy word). In the objective's sector (guidance first) the freighters
--                            and miners near the ship are deep-scanned one after the other, nearest first, those whose
--                            cargo shows a ware of the mission first; none near: the guidance flight
--   rule scan_leak      280  a signal leak to open (story_hq_discovery's data leaks on the Pioneer HQ, unlock finished):
--                            before approach, which would only fly to it. Scan mode on, the leak the target, the
--                            autopilot to it; from where it stops the throttle keys take the ship in to
--                            M.BOT_SCAN_LEAK_RANGE (the unlock is X4's, in scan mode, close to the leak); a leak still
--                            there after M.BOT_TRY_READINGS readings: the autopilot again (another approach), given up
--                            after M.BOT_SCAN_LEAK_TRIES approaches. Never for a repair mission (ctx.scan_unlock_fails)
--   rule scan_station   285  a station's scan (GM_Scan sub-kind B: reveal 24-26 % of it): before approach (the station
--                            range, 6 km, is far too far for a module) and fight (a hostile station is not shot). Within
--                            M.BOT_SCAN_SWEEP_RANGE the station's modules (GetStationModules) are visited nearest first:
--                            the autopilot to the module (the ship arrives facing it, the module in view), a look of
--                            M.BOT_SCAN_LOOK_READINGS readings; no discovery (the objective's progress, the module's
--                            name unlocked): the throttle keys take the ship in to M.BOT_SCAN_MODULE_NEAR and it looks
--                            again; then the next module. Already discovered modules are left out; after a round with
--                            the progress short, another round (M.BOT_SCAN_ROUNDS), then it holds there
--   rule scan_ship      290  a ship's deep scan (GM_Scan sub-kind A, 97-99 % of a warship that is often hostile): before
--                            approach and fight. Object scanner mk2 on the own ship once (cheat cue BotScanKit,
--                            tools/dev/native_gate_bot_scan.xml: the deep scan reveals up to the scanner's level), scan
--                            mode on, the ship the target, the autopilot follows it, guns off; within
--                            M.BOT_SCAN_SHIP_RANGE (or X4's can-scan test true, gate.scan_diag) the scan's start
--                            (gate.scan_start) once, again only when the scan is no longer running (scan_diag
--                            scanning=0: finished short of the level, or lost) or, without scan_diag, every
--                            M.BOT_SCAN_AGAIN readings
--   rule scan_hold      390  an intelligence/scan mission's hostile ship or station that no scan rule took (a fly-to
--                            step, out of the sweep's range): just before fight, it holds fire (guns off) instead
-- The built-in scan rule (500) stays for what these leave (a target object of another class).
-- Calls (all of them captured and replayed in the player's scope, the bot's known ones): SetSofttarget,
-- StartPlayerActivity('scan'), StartAutoPilot / StopAutoPilot, gate.scan_start (StartScan, flight family),
-- gate.pilot_stock_inject through ctx.tap (the throttle keys), AddUITriggeredEvent through ctx.cheat (BotScanKit).
-- Reads only: GetNumStationModules / GetStationModules, IsInfoUnlockedForPlayer, GetDistanceBetween, IsComponentClass,
-- GetComponentData (sectorid, cargo, primarypurpose), GetContainedObjectsByOwner, gate.scan_diag.
-- MP: the scan's start is repeated only when scan_diag says the last one ended (a repeated start for players 2..N
-- might reset the progress, GM_Scan's MP notes); the deep scan's success is heard on global.$PlayerControlledGroup,
-- so another player's scan of the same target counts too (stock cross-talk, not the bot's).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'uint32_t GetNumStationModules(UniverseID stationid, bool includeconstructions, bool includewrecks);',
  'uint32_t GetStationModules(UniverseID* result, uint32_t resultlen, UniverseID stationid, bool includeconstructions, bool includewrecks);',
  'bool IsInfoUnlockedForPlayer(UniverseID componentid, const char* infostring);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_SCAN_KIT='BotScanKit'      -- the cheat cue's control (native_gate_bot_scan.xml): object scanner mk2 on the ship
M.BOT_SCAN_SHIP_RANGE=1500       -- metres: near enough for the deep scan's start (X4's test: 1.5 times the scan range)
M.BOT_SCAN_AGAIN=3               -- readings between two starts when the gate cannot say whether a scan runs
M.BOT_SCAN_ANY_STARTS=2          -- starts on one ship of a "scan any ship" objective before the next (the first may
                                 -- have run before the scanner software was in)
M.BOT_SCAN_ANY_RANGE=30000       -- metres: ships farther than this are no candidates
M.BOT_SCAN_PURPOSES={trade=true,mine=true}   -- the ships that carry wares
M.BOT_SCAN_SWEEP_RANGE=12000     -- metres from the station's centre: the module sweep's reach (approach brings it in)
M.BOT_SCAN_MODULE_NEAR=350       -- metres to a module's centre: close (live: a 683 m module seen at 391 m)
M.BOT_SCAN_LOOK_READINGS=2       -- readings looking at a module before the next way
M.BOT_SCAN_FLY_READINGS=20       -- readings of one autopilot flight or throttle approach at most
M.BOT_SCAN_ROUNDS=3              -- rounds over the station's modules
M.BOT_SCAN_LEAK_TAKE=5000        -- metres: a leak nearer than this is the rule's (approach brings the ship in)
M.BOT_SCAN_LEAK_RANGE=40         -- metres: close enough for the unlock
M.BOT_SCAN_LEAK_SLOW=150         -- metres: nearer than this the throttle comes back
M.BOT_SCAN_LEAK_TRIES=4          -- approaches to one leak before it is given up
M.BOT_SCAN_TAPS=3                -- accelerate taps at most in a scan's approach
M.BOT_SCAN_CLOSING=5             -- metres less than at the last reading: closing in
M.BOT_SCAN_HOLD_SKIP={destroy=true,kill=true,attack=true}   -- objectives where the guns are wanted
-- every faction of the game's libraries but the player's own (the hunt's list: the owners of the ships to scan)
M.BOT_SCAN_FACTIONS={'xenon','khaak','scaleplate','buccaneers','yaki','fallensplit','loanshark','smuggler','scavenger',
 'outlaw','criminal','holyorderfanatic','alliance','antigone','argon','boron','court','freesplit','hatikvah','holyorder',
 'kaori','ministry','paranid','pioneers','split','teladi','terran','trinity'}

-- ---------------------------------------------------------------------------------------------------------------------
-- Reads.

-- The station's modules (decimal digits), or {} when X4 answers none.
function M.scan_modules(ctx,station)
 local ok,list=pcall(function()
  local C=ctx.C
  local id=ctx.u64(station)
  local out={}
  local count=tonumber(C.GetNumStationModules(id,false,false)) or 0
  if count<=0 then
   return out
  end
  local buffer=ffi.new('UniverseID[?]',count)
  count=tonumber(C.GetStationModules(buffer,count,id,false,false)) or 0
  for i=0,count-1 do
   out[#out+1]=ctx.plain(buffer[i])
  end
  return out
 end)
 return ok and list or {}
end

-- Whether the player knows a module (its name unlocked: discovered); false when X4 cannot say.
function M.scan_known(ctx,digits)
 local ok,known=pcall(function()
  return ctx.C.IsInfoUnlockedForPlayer(ctx.u64(digits),'name')
 end)
 return ok and known==true
end

-- Metres from the own ship to a component, -1 when unknown.
function M.scan_distance(ctx,id)
 local ok,distance=pcall(ctx.C.GetDistanceBetween,ctx.ship,id)
 return ok and tonumber(distance) or -1
end

-- What X4's can-scan test finds for this client's player and its target (gate.scan_diag): {scanning, can}, nil without.
function M.scan_diag(ctx)
 local gate=ctx.tools.gate
 if not (gate and gate.scan_diag) then
  return nil
 end
 local ok,text=pcall(gate.scan_diag)
 if not ok or text==nil then
  return nil
 end
 text=tostring(text)
 return {scanning=text:match('scanning=(%-?%d+)'),can=text:match('can=(%-?%d+)')}
end

-- Whether the last scan started on the current scan target has ended (or, without scan_diag, had its readings).
function M.scan_over(ctx)
 local state=ctx.state
 if (state.scan_started or 0)==0 then
  return false
 end
 local diag=M.scan_diag(ctx)
 if diag and diag.scanning then
  return diag.scanning~='1'
 end
 return (state.scan_wait or 0)>=M.BOT_SCAN_AGAIN-1
end

-- The own ship's sector as decimal digits ('' unknown).
local function own_sector(ctx)
 local ok,sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if not ok or not sector then
  return '',nil
 end
 return ctx.plain(ctx.env.ConvertIDTo64Bit(sector)),sector
end

-- Ships near the own ship that may carry the mission's ware: {id, lua, digits, distance, rank}, best first (rank 0:
-- its cargo shows a wanted ware, 1: a trader or miner, 2: purpose unknown), none scanned before.
function M.scan_candidates(ctx)
 local env=ctx.env
 local C=ctx.C
 local _,sector=own_sector(ctx)
 if not sector then
  return {}
 end
 local done=ctx.state.scan_any_done or {}
 local wanted={}
 for _,w in ipairs(ctx.wares or {}) do
  wanted[w.ware]=true
 end
 local list={}
 for _,faction in ipairs(M.BOT_SCAN_FACTIONS) do
  local found,objects=pcall(env.GetContainedObjectsByOwner,faction,sector)
  for _,object in ipairs(found and type(objects)=='table' and objects or {}) do
   local digits=ctx.plain(env.ConvertIDTo64Bit(object))
   local id=ctx.u64(digits)
   if not done[digits] and C.IsComponentClass(id,'ship') and not C.IsComponentClass(id,'spacesuit') then
    local distance=M.scan_distance(ctx,id)
    if distance>=0 and distance<=M.BOT_SCAN_ANY_RANGE then
     local rank
     local ok,cargo=pcall(env.GetComponentData,object,'cargo')
     if ok and type(cargo)=='table' then
      for ware,amount in pairs(cargo) do
       if wanted[ware] and (tonumber(amount) or 0)>0 then
        rank=0
       end
      end
     end
     if not rank then
      local ok2,purpose=pcall(env.GetComponentData,object,'primarypurpose')
      if ok2 and M.BOT_SCAN_PURPOSES[tostring(purpose)] then
       rank=1
      elseif not ok2 or purpose==nil then
       rank=2
      end
     end
     if rank then
      list[#list+1]={id=id,lua=object,digits=digits,distance=distance,rank=rank}
     end
    end
   end
  end
 end
 table.sort(list,function(first,second)
  if first.rank~=second.rank then
   return first.rank<second.rank
  end
  if first.distance~=second.distance then
   return first.distance<second.distance
  end
  return first.digits<second.digits
 end)
 return list
end

M.reader{name='scan',order=20,read=function(ctx)
 ctx.scan_objective=false
 ctx.scan_leak=false
 ctx.scan_unlock_fails=false
 ctx.scan_leak_distance=-1
 if not (ctx.has_ship and M.reading(ctx)) then
  return
 end
 local kind=ctx.objective_type or ''
 ctx.scan_objective=kind=='scan' or (kind=='' and M.any(ctx.words,M.BOT_SCAN_WORDS))
 ctx.scan_unlock_fails=ctx.words.repair==true
 if ctx.kind=='object' then
  local ok,leak=pcall(ctx.C.IsComponentClass,ctx.target,'signalleak')
  ctx.scan_leak=ok and leak==true
  if ctx.scan_leak and not (ctx.lookup_ok and not ctx.same_sector) then
   ctx.scan_leak_distance=M.scan_distance(ctx,ctx.target)
  end
 end
 if ctx.scan_leak then
  ctx.row_extra[#ctx.row_extra+1]='leak='..(ctx.scan_unlock_fails and 'repair' or 'unlock')
 end
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- Ways.

-- The scan mode on (once per bot: the built-in scan rule's flag).
local function scan_mode(ctx,parts)
 if not ctx.state.scan then
  ctx.state.scan=true
  ctx.C.StartPlayerActivity('scan')
  parts[#parts+1]='mode'
 end
end

-- The throttle keys take the ship in along its heading (the autopilot's, which faced the object) to `range` metres;
-- creep holds the taps and the last distance. Answers 'there...' (in range), 'passed' (it grows: passed by), or the tap.
function M.scan_creep(ctx,creep,distance,range,slow)
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  ctx.state.follow=nil
 end
 local was=creep.last
 creep.last=distance
 creep.taps=creep.taps or 0
 if distance<=range then
  if creep.taps>0 then
   ctx.tap(M.BOT_KEY_DECELERATE)
   creep.taps=creep.taps-1
   return 'there brake taps='..creep.taps
  end
  return 'there'
 end
 if was and distance>was+M.BOT_RECEDE then
  return 'passed'
 end
 local closing=was and distance<was-M.BOT_SCAN_CLOSING
 if not closing and creep.taps<M.BOT_SCAN_TAPS then
  ctx.tap(M.BOT_KEY_ACCELERATE)
  creep.taps=creep.taps+1
  return 'tap taps='..creep.taps
 end
 if closing and distance<=slow and creep.taps>1 then
  ctx.tap(M.BOT_KEY_DECELERATE)
  creep.taps=creep.taps-1
  return 'brake taps='..creep.taps
 end
 return 'coast taps='..creep.taps
end

-- Follow a ship and deep-scan it: the scanner software once, the target, scan mode, the autopilot on it, guns off,
-- the scan's start within reach, again only when the last one ended.
function M.scan_follow(ctx,target,lua,digits,distance,label)
 local state=ctx.state
 local C=ctx.C
 local parts={label,digits}
 ctx.guns(false)
 if not state.scan_kit then
  state.scan_kit=true
  ctx.cheat(M.BOT_SCAN_KIT,{ship=ctx.lua_id(ctx.own_ship())})
  parts[#parts+1]='kit'
 end
 if state.scan_target~=digits then
  state.scan_target=digits
  state.scan_started=0
  state.scan_wait=0
  state.target=digits
  C.SetSofttarget(target,'')
 end
 scan_mode(ctx,parts)
 if not C.IsAutoPilotActive() or state.follow~=digits then
  state.follow=digits
  ctx.env.StartAutoPilot(lua)
  parts[#parts+1]='follow'
 end
 local diag=M.scan_diag(ctx)
 local reach=(distance>=0 and distance<=M.BOT_SCAN_SHIP_RANGE) or (diag~=nil and diag.can=='1')
 if not reach then
  parts[#parts+1]='closing distance='..math.floor(distance)
  return table.concat(parts,' ')
 end
 local due
 if state.scan_started==0 then
  due=true
 elseif diag and diag.scanning then
  due=diag.scanning~='1'
 else
  state.scan_wait=state.scan_wait+1
  due=state.scan_wait>=M.BOT_SCAN_AGAIN
 end
 if due then
  state.scan_started=state.scan_started+1
  state.scan_wait=0
  local gate=ctx.tools.gate
  local ok,answer=pcall(function()
   return gate.scan_start()
  end)
  parts[#parts+1]='start='..tostring(ok and answer)..' try='..state.scan_started
 else
  parts[#parts+1]='scanning try='..state.scan_started
 end
 return table.concat(parts,' ')
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rules.

-- "Scan any ship that carries <ware>" (no object): the candidates near the ship, one after the other.
M.rule{name='scan_any',order=95,
 when=function(ctx)
  return ctx.has_ship and ctx.kind=='place' and ctx.objective_type=='scan' and not M.any(ctx.words,M.BOT_FIGHT_WORDS)
 end,
 act=function(ctx)
  local state=ctx.state
  local C=ctx.C
  ctx.guns(false)
  state.scan_any_done=state.scan_any_done or {}
  if ctx.class=='sector' and own_sector(ctx)~=ctx.target_id then
   return 'scan_any to_sector '..ctx.fly_guidance(ctx.text,false)
  end
  local pick=state.scan_any_pick
  local distance=-1
  if pick then
   distance=M.scan_distance(ctx,pick.id)
   if distance<0 or not C.IsComponentClass(pick.id,'ship') then
    state.scan_any_done[pick.digits]='gone'
    pick=nil
   elseif state.scan_target==pick.digits and (state.scan_started or 0)>=M.BOT_SCAN_ANY_STARTS and M.scan_over(ctx) then
    state.scan_any_done[pick.digits]='scanned'
    pick=nil
   end
  end
  local note=''
  if not pick then
   local list=M.scan_candidates(ctx)
   pick=list[1]
   state.scan_any_pick=pick
   if not pick then
    return 'scan_any none '..ctx.fly_guidance(ctx.text,false)
   end
   distance=pick.distance
   note=' rank='..pick.rank..' left='..#list
  end
  return M.scan_follow(ctx,pick.id,pick.lua,pick.digits,distance,'scan_any')..note
 end}

-- The leak's stages. Each answers the reading's action text, or sets the next stage and answers nil (that stage then
-- runs in the same reading; 'fly' is the last).

-- A new leak: its own approach state, and the leak the target.
local function leak_begin(ctx)
 local state=ctx.state
 state.scan_leak=ctx.target_id
 state.scan_leak_stage='fly'
 state.scan_leak_tries=0
 state.scan_leak_wait=0
 state.scan_leak_creep={taps=0}
 state.target=ctx.target_id
 ctx.C.SetSofttarget(ctx.target,'')
end

-- The autopilot flies to the leak until it stops, the leak is in range, or the flight took too long.
local function leak_flying(ctx,distance,parts)
 local state=ctx.state
 state.scan_leak_wait=state.scan_leak_wait+1
 local flying=ctx.C.IsAutoPilotActive() and state.scan_leak_wait<M.BOT_SCAN_FLY_READINGS
 if distance>M.BOT_SCAN_LEAK_RANGE and flying then
  parts[#parts+1]='flying distance='..math.floor(distance)
  return table.concat(parts,' ')
 end
 state.scan_leak_stage='close'
 state.scan_leak_wait=0
 state.scan_leak_creep.last=nil
 return nil
end

-- The throttle keys take the ship in to the unlock's range; passed by, or stuck: another approach.
local function leak_close(ctx,distance,parts)
 local state=ctx.state
 local moved=M.scan_creep(ctx,state.scan_leak_creep,distance,M.BOT_SCAN_LEAK_RANGE,M.BOT_SCAN_LEAK_SLOW)
 local there=moved:find('^there')~=nil
 state.scan_leak_wait=state.scan_leak_wait+1
 if there then
  state.scan_leak_stage='wait'
  state.scan_leak_wait=0
 end
 local going=moved~='passed' and state.scan_leak_wait<M.BOT_SCAN_FLY_READINGS
 if there or going then
  parts[#parts+1]='close '..moved..' distance='..math.floor(distance)
  return table.concat(parts,' ')
 end
 if moved=='passed' then
  parts[#parts+1]='passed'
 else
  parts[#parts+1]='close_stuck'
 end
 state.scan_leak_stage='fly'
 return nil
end

-- In range: the throttle back to zero, and a few readings for X4's unlock; the leak still there: another approach.
local function leak_wait(ctx,distance,parts)
 local state=ctx.state
 local creep=state.scan_leak_creep
 state.scan_leak_wait=state.scan_leak_wait+1
 if creep.taps>0 then
  ctx.tap(M.BOT_KEY_DECELERATE)
  creep.taps=creep.taps-1
 end
 if state.scan_leak_wait<M.BOT_TRY_READINGS then
  parts[#parts+1]='unlock wait='..state.scan_leak_wait..' distance='..math.floor(distance)
  return table.concat(parts,' ')
 end
 parts[#parts+1]='unlock no_answer'
 state.scan_leak_stage='fly'
 return nil
end

-- (Another) approach by the autopilot, or the leak given up after M.BOT_SCAN_LEAK_TRIES of them.
local function leak_fly(ctx,distance,parts)
 local state=ctx.state
 local creep=state.scan_leak_creep
 state.scan_leak_tries=state.scan_leak_tries+1
 if state.scan_leak_tries>M.BOT_SCAN_LEAK_TRIES then
  state.scan_leak_given=state.scan_leak_given or {}
  state.scan_leak_given[ctx.target_id]=true
  parts[#parts+1]='gave_up tries='..(state.scan_leak_tries-1)
  return table.concat(parts,' ')
 end
 creep.taps=0          -- the autopilot sets the speed now
 creep.last=nil
 state.follow=ctx.target_id
 ctx.env.StartAutoPilot(ctx.target_lua)
 state.scan_leak_stage='flying'
 state.scan_leak_wait=0
 parts[#parts+1]='fly try='..state.scan_leak_tries..' distance='..math.floor(distance)
 return table.concat(parts,' ')
end

local LEAK_STAGES={flying=leak_flying,close=leak_close,wait=leak_wait}
local LEAK_STAGE_COUNT=3

-- A signal leak to open in scan mode: the autopilot to it, then the throttle keys in to the unlock's range.
M.rule{name='scan_leak',order=280,
 when=function(ctx)
  if not (ctx.kind=='object' and ctx.scan_leak and not ctx.scan_unlock_fails and not M.any(ctx.words,M.BOT_FIGHT_WORDS)) then
   return false
  end
  local distance=ctx.scan_leak_distance
  if distance<0 or distance>M.BOT_SCAN_LEAK_TAKE then
   return false
  end
  return not (ctx.state.scan_leak_given or {})[ctx.target_id]
 end,
 act=function(ctx)
  local state=ctx.state
  local distance=ctx.scan_leak_distance
  local parts={'leak',ctx.target_id}
  ctx.guns(false)
  if state.scan_leak~=ctx.target_id then
   leak_begin(ctx)
  end
  scan_mode(ctx,parts)
  for _=1,LEAK_STAGE_COUNT do
   local stage=LEAK_STAGES[state.scan_leak_stage]
   if not stage then
    break
   end
   local text=stage(ctx,distance,parts)
   if text then
    return text
   end
  end
  return leak_fly(ctx,distance,parts)
 end}

-- The station sweep's parts: the module to look at next, and a module's stages (each answers the action text, or sets
-- the next stage and answers nil; 'close' is the last).

-- The nearest module of the station not seen, known or tried yet (and how many are left), or nil.
local function sweep_nearest(ctx,station)
 local seen=ctx.state.scan_seen
 local best
 local left=0
 for _,digits in ipairs(M.scan_modules(ctx,station)) do
  if not seen[digits] and M.scan_known(ctx,digits) then
   seen[digits]='known'
  end
  if not seen[digits] then
   local distance=M.scan_distance(ctx,ctx.u64(digits))
   if distance>=0 then
    left=left+1
    local nearer=best and (distance<best.distance or (distance==best.distance and digits<best.digits))
    if not best or nearer then
     best={digits=digits,distance=distance}
    end
   end
  end
 end
 return best,left
end

-- The next module to look at (state.scan_module), or the action text when there is none: no modules, a new round
-- over the tried ones, or all rounds done (the ship holds there).
local function sweep_next(ctx,station,parts)
 local state=ctx.state
 if #M.scan_modules(ctx,station)==0 then
  ctx.settle()
  parts[#parts+1]='no_modules progress='..ctx.progress
  return table.concat(parts,' ')
 end
 local best,left=sweep_nearest(ctx,station)
 if best then
  state.scan_module={digits=best.digits,id=ctx.u64(best.digits),lua=ctx.lua_id(best.digits),stage='fly',wait=0,
   progress=ctx.current,creep={taps=0}}
  parts[#parts+1]='module='..best.digits..' left='..left..' round='..state.scan_round
  return nil
 end
 if state.scan_round>=M.BOT_SCAN_ROUNDS then
  ctx.settle()
  parts[#parts+1]='exhausted rounds='..state.scan_round..' progress='..ctx.progress
  return table.concat(parts,' ')
 end
 state.scan_round=state.scan_round+1
 for digits,why in pairs(state.scan_seen) do
  if why=='tried' then
   state.scan_seen[digits]=nil
  end
 end
 parts[#parts+1]='round='..state.scan_round
 return table.concat(parts,' ')
end

-- The autopilot to the module: the ship arrives facing it.
local function module_fly(ctx,module,distance,parts)
 ctx.state.follow=module.digits
 ctx.env.StartAutoPilot(module.lua)
 module.stage='flying'
 module.wait=0
 parts[#parts+1]='fly distance='..math.floor(distance)
 return table.concat(parts,' ')
end

local function module_flying(ctx,module,distance,parts)
 module.wait=module.wait+1
 local flying=ctx.C.IsAutoPilotActive() and module.wait<M.BOT_SCAN_FLY_READINGS
 if flying and distance>M.BOT_SCAN_MODULE_NEAR then
  parts[#parts+1]='flying distance='..math.floor(distance)
  return table.concat(parts,' ')
 end
 module.stage='look'
 module.wait=0
 return nil
end

-- A look of M.BOT_SCAN_LOOK_READINGS readings; not seen: closer (after the first look, when still far), else tried.
local function module_look(ctx,module,distance,parts)
 module.wait=module.wait+1
 if module.wait<=M.BOT_SCAN_LOOK_READINGS then
  parts[#parts+1]=module.stage..' n='..module.wait..' distance='..math.floor(distance)..' progress='..ctx.progress
  return table.concat(parts,' ')
 end
 if module.stage=='look' and distance>M.BOT_SCAN_MODULE_NEAR then
  module.stage='close'
  module.wait=0
  module.creep.last=nil
  return nil
 end
 ctx.state.scan_seen[module.digits]='tried'
 ctx.state.scan_module=nil
 parts[#parts+1]='not_seen distance='..math.floor(distance)
 return table.concat(parts,' ')
end

-- The throttle keys take the ship in, facing the module; there (or passed, or long enough): the second look.
local function module_close(ctx,module,distance,parts)
 local slow=2*M.BOT_SCAN_MODULE_NEAR
 local moved=M.scan_creep(ctx,module.creep,distance,M.BOT_SCAN_MODULE_NEAR,slow)
 module.wait=module.wait+1
 if moved:find('^there') or moved=='passed' or module.wait>=M.BOT_SCAN_FLY_READINGS then
  module.stage='look_close'
  module.wait=0
 end
 parts[#parts+1]='close '..moved..' distance='..math.floor(distance)
 return table.concat(parts,' ')
end

local MODULE_STAGES={fly=module_fly,flying=module_flying,look=module_look,look_close=module_look,close=module_close}
local MODULE_STAGE_COUNT=4   -- the longest chain in one reading: flying, look, close

-- A station's scan: its modules one after the other, each in view and close.
M.rule{name='scan_station',order=285,
 when=function(ctx)
  return ctx.kind=='object' and ctx.scan_objective and ctx.class=='station' and ctx.same_sector and ctx.distance>=0 and
   ctx.distance<=M.BOT_SCAN_SWEEP_RANGE and not M.any(ctx.words,M.BOT_FIGHT_WORDS)
 end,
 act=function(ctx)
  local state=ctx.state
  local station=ctx.target_id
  local parts={'sweep'}
  ctx.guns(false)
  if state.scan_station~=station then
   state.scan_station=station
   state.scan_seen={}
   state.scan_round=1
   state.scan_module=nil
  end
  scan_mode(ctx,parts)
  local module=state.scan_module
  -- the module looked at is discovered (its name known, or the objective's progress moved): the next one
  if module and (ctx.current>module.progress or M.scan_known(ctx,module.digits)) then
   state.scan_seen[module.digits]='seen'
   parts[#parts+1]='seen='..module.digits..' progress='..ctx.progress
   state.scan_module=nil
  end
  if state.scan_module then
   parts[#parts+1]='module='..module.digits
  else
   local text=sweep_next(ctx,station,parts)
   if text then
    return text
   end
  end
  module=state.scan_module
  local distance=M.scan_distance(ctx,module.id)
  for _=1,MODULE_STAGE_COUNT do
   local text=MODULE_STAGES[module.stage](ctx,module,distance,parts)
   if text then
    return text
   end
  end
  return table.concat(parts,' ')
 end}

-- A ship's deep scan: follow it and scan, never shoot it.
M.rule{name='scan_ship',order=290,
 when=function(ctx)
  return ctx.kind=='object' and ctx.scan_objective and ctx.class=='ship' and ctx.same_sector and
   not M.any(ctx.words,M.BOT_FIGHT_WORDS)
 end,
 act=function(ctx)
  return M.scan_follow(ctx,ctx.target,ctx.target_lua,ctx.target_id,ctx.distance,'scan ship')
 end}

-- An intelligence mission's hostile target that no scan rule took: hold fire (the fight rule would destroy it and fail
-- the mission).
M.rule{name='scan_hold',order=390,
 when=function(ctx)
  return ctx.kind=='object' and ctx.hostile and (ctx.class=='ship' or ctx.class=='station') and
   M.any(ctx.words,M.BOT_SCAN_WORDS) and not M.any(ctx.words,M.BOT_FIGHT_WORDS) and
   not M.BOT_SCAN_HOLD_SKIP[ctx.objective_type or '']
 end,
 act=function(ctx)
  ctx.settle()
  return 'scan hold_fire objective='..((ctx.objective_type or '')~='' and ctx.objective_type or '-')
 end}
