-- Collect (a reader and two rules of the mission bot, tools/dev/native_gate_mission_bot.lua): drops, as a person picks
-- them up. Playbooks of 23 Nov (GM_RetrieveItem 1, GM_FindObject 1, the Danger Area guild missions,
-- Targetted_Individual, tutorial_flight, story_yaki, story_diplomacy_intro ...): the objective names a drop
-- (objective.collect: class collectable) or a lockbox (objective.unlock); without this file the bot flew the autopilot
-- to 1.5 km of it and the rule 'near' waited there for ever. X4 counts a drop only when a player-owned ship flies
-- through it (killmethod.collected), so the bot flies through it. A lockbox is opened by rule subtarget_lockbox
-- (tools/dev/native_gate_bot_subtarget.lua, backlog fight_subtargets: its locks are shot, never the box); this file
-- reads the box (ctx.collect_box) and picks up what it spills.
--
-- Reader 'collect' (order 20, after the objective reader):
--   ctx.collect_choice: the drop to go for, {id=<UniverseID>, lua=<Lua ID>, digits, class='collectable', distance (-1
--     in another sector), source, retries}. Source 'objective': one of the objective's targets (all of them are read;
--     the drop gone for at the last reading is kept while it is there and no other one is clearly nearer, else the
--     nearest in the player's sector). Source 'near': an ownerless drop within M.BOT_COLLECT_LOOT_RANGE of the ship
--     (GetContainedObjectsByOwner), looked for only for M.BOT_COLLECT_LOOT_READINGS readings after a kill or an opened
--     lockbox, or while X4 names the active objective a collect ('collect', 'pickup') and none of its targets is a drop.
--   ctx.collect_box: the objective's lockbox (the same fields, class 'lockbox', and locks, hull as read), for the
--   loot window below and for rule subtarget_lockbox, which opens it.
--   Its words in the row: collect=<id>/<class>/<source>, and box=<id>/<locks>.
--   A kill opens the loot window: the objective's fight target of the last reading has left the world, or the hunt's
--   prey of a reading in which the hunt answered has (the hunt's act records its prey in ctx.state.hunt_prey,
--   native_gate_bot_hunt.lua, and so does the guard's guard_prey for prey near a protected object; this reader takes
--   it and clears it, so a prey counts only for the reading after the hunt answered). So does an objective lockbox
--   seen at the last reading that has gone or reads 0 locks (whoever opened it).
--   This reader keeps its own bookkeeping in ctx.state.collect_* (the mission, skips, the last fight target and
--   lockboxes, the loot window), as the module's READER contract allows: a kill or an opened box must be seen on every
--   reading, whichever rule answers; all of it is worked out first and written at the end, so a reader that raises
--   leaves it as it was.
-- Rule 'collect' (order 290): the objective's drop. After undock (200: undock first when docked elsewhere), before
--   approach (300: it stops the autopilot at 1.5 km and hands over to 'near') and before fight (400). A drop of the
--   objective also goes before its lockbox: subtarget_lockbox (247) stands aside while there is one.
-- Rule 'collect_loot' (order 86): a drop near the ship after a kill or an opened lockbox. After the boarding rules
--   (84, 85), whose operation holds the ship by the boarded one; before hunt (90) and place (100), so that the drop next
--   to the ship is picked up before the guidance flight takes the ship elsewhere; it stands aside while a hostile is
--   within M.BOT_FIGHT_RANGE (the fight or the hunt answers then).
--
-- A drop, the ways in turn (feedback: the drop leaves the world or the objective's progress moves):
--   1. far (beyond M.BOT_COLLECT_RANGE or in another sector): the autopilot to it (StartAutoPilot);
--   2. near: the autopilot stays on (or is asked once), and the container magnet is tapped (INPUT_STATE_LOOTMAGNET);
--   3. the autopilot stopped short: the throttle keys take the ship through it (accelerate taps while it comes nearer,
--      decelerate taps once it has passed, the autopilot again to turn back when it passed by M.BOT_COLLECT_PASSED),
--      the magnet tapped whenever no throttle key is due;
--   4. stalled (M.BOT_COLLECT_GIVE_UP readings near it in a row without coming M.BOT_COLLECT_GAIN nearer, or
--      M.BOT_COLLECT_PASSES turn-backs): it is set aside for M.BOT_COLLECT_RETRY readings (the next drop, or the other
--      rules); when every drop of the objective is set aside they are all taken again at once, and a retry starts with
--      the other near way (odd retries the throttle keys, even ones the autopilot).
-- The lockbox's own rule, collect_lockbox (fire at the box with a hull guard), was a stopgap until fight_subtargets:
-- that behaviour (subtarget_lockbox) shoots the box's locks and never the box itself, so collect no longer fires at it.
--
-- Lockstep: every world-changing call is one the UI replay captures (StartAutoPilot, StopAutoPilot, SetSofttarget,
-- gate.pilot_aim_script through ctx.guns, gate.pilot_stock_inject through ctx.tap: accelerate 13, decelerate 14 and the
-- loot magnet 80 = 0x50 are in the stock replay set, players/input/pilot_stock.h pstk_replay_states); the rest are reads.
local M=X4LAN_MISSION_BOT

M.BOT_COLLECT_RANGE=2500         -- metres: nearer than this a drop is flown into (the autopilot alone farther)
M.BOT_COLLECT_TOUCH=40           -- metres: this near the ship coasts on (no more accelerate taps)
M.BOT_COLLECT_PASSED=600         -- metres: passed a drop by this much, the autopilot turns the ship back
M.BOT_COLLECT_GAIN=20            -- metres nearer than at the last reading: the ship is making headway
M.BOT_COLLECT_GIVE_UP=10         -- readings in a row near a drop without headway before it is set aside
M.BOT_COLLECT_PASSES=4           -- turn-backs at one drop before it is set aside
M.BOT_COLLECT_RETRY=10           -- readings a drop or lockbox is set aside for
M.BOT_COLLECT_SWITCH=300         -- metres: another drop this much nearer than the one gone for takes its place
M.BOT_COLLECT_LOOT_RANGE=3000    -- metres: ownerless drops nearer than this are looked for after a kill
M.BOT_COLLECT_LOOT_READINGS=15   -- readings after a kill or an opened lockbox in which drops near the ship are picked up
M.BOT_COLLECT_TARGETS_MAX=16     -- objective targets read at most
M.BOT_KEY_LOOTMAGNET=80         -- the input state of the container magnet (INPUT_STATE_LOOTMAGNET, 0x50)
-- X4's active objective types that ask for a pickup (GetActiveObjectiveType; not read live yet: see objtype= in rows)
M.BOT_COLLECT_OBJECTIVE_TYPES={collect=true,pickup=true}

-- ---------------------------------------------------------------------------------------------------------------------
-- Reading helpers (reads only).

-- The sector of an object as text (to compare), and as X4 answered it (to pass on); nil when it cannot be read.
local function sector_of(ctx,object_lua)
 local ok,sector=pcall(ctx.env.GetComponentData,object_lua,'sectorid')
 if not ok or sector==nil then
  return nil,nil
 end
 return tostring(sector),sector
end

-- Whether an object (by its digits) is still in the world; true when X4's check is not there to ask.
local function exists(ctx,digits)
 local check=ctx.env.IsValidComponent
 if not check then
  return true
 end
 local ok,valid=pcall(check,ctx.lua_id(digits))
 if not ok then
  return true
 end
 return valid and true or false
end

-- What a pickup object is: 'lockbox', 'collectable' or nil (a lockbox is asked first).
local function pickup_class(ctx,id)
 if ctx.C.IsComponentClass(id,'lockbox') then
  return 'lockbox'
 end
 if ctx.C.IsComponentClass(id,'collectable') then
  return 'collectable'
 end
 return nil
end

-- A lockbox's locks and hull (per cent), each nil when it cannot be read.
local function lockbox_reading(ctx,object_lua)
 local ok,locks,hull=pcall(ctx.env.GetComponentData,object_lua,'numlocks','hullpercent')
 if not ok then
  return nil,nil
 end
 return tonumber(locks),tonumber(hull)
end

-- An entry for a pickup object: its IDs, class and distance (-1 when it is in another sector than the ship).
local function entry_of(ctx,id,class,source,own_sector)
 local digits=ctx.plain(id)
 local object_lua=ctx.lua_id(digits)
 local distance=-1
 local sector=sector_of(ctx,object_lua)
 if own_sector~=nil and sector==own_sector then
  distance=ctx.C.GetDistanceBetween(ctx.ship,id)
 end
 return {id=id,lua=object_lua,digits=digits,class=class,distance=distance,source=source}
end

-- Whether a is a better pick than b: in the ship's sector beats elsewhere, then the nearer one.
local function better(a,b)
 if b==nil then
  return true
 end
 if a.distance>=0 and b.distance<0 then
  return true
 end
 return a.distance>=0 and a.distance<b.distance
end

-- Of several entries the one gone for (keep: its digits) while it is among them and no other one is clearly nearer,
-- else the nearest one in the ship's sector, else the first one elsewhere; nil for none.
local function pick(entries,keep)
 local best
 local kept
 for _,entry in ipairs(entries) do
  if better(entry,best) then
   best=entry
  end
  if keep and entry.digits==keep then
   kept=entry
  end
 end
 if kept and best and kept~=best then
  local clearly=best.distance>=0 and (kept.distance<0 or best.distance+M.BOT_COLLECT_SWITCH<kept.distance)
  if not clearly then
   return kept
  end
 end
 return best
end

-- Whether an object is set aside at this reading.
local function set_aside(ctx,skipped,digits)
 local until_reading=skipped[digits]
 return until_reading~=nil and ctx.readings<until_reading
end

-- The objective's targets that are drops or lockboxes: the drops, the drops set aside, the lockboxes (not set aside).
local function objective_pickups(ctx,own_sector,skipped)
 local count=math.max(ctx.num_targets or 0,1)
 count=math.min(count,M.BOT_COLLECT_TARGETS_MAX)
 local drops,aside,boxes={},{},{}
 for index=1,count do
  local id=ctx.C.GetMissionIDObjectiveTarget(ctx.mid,index)
  if tonumber(id)~=0 then
   local class=pickup_class(ctx,id)
   if class then
    local entry=entry_of(ctx,id,class,'objective',own_sector)
    if class=='lockbox' then
     entry.locks,entry.hull=lockbox_reading(ctx,entry.lua)
     boxes[#boxes+1]=entry
    elseif set_aside(ctx,skipped,entry.digits) then
     aside[#aside+1]=entry
    else
     drops[#drops+1]=entry
    end
   end
  end
 end
 return drops,aside,boxes
end

-- Ownerless drops (no lockboxes) in the ship's sector within M.BOT_COLLECT_LOOT_RANGE (not set aside).
local function near_drops(ctx,own_sector,own_sector_id,skipped)
 local entries={}
 local ok,objects=pcall(ctx.env.GetContainedObjectsByOwner,'ownerless',own_sector_id)
 if not ok or type(objects)~='table' then
  return entries
 end
 for _,object in ipairs(objects) do
  local digits=ctx.plain(ctx.env.ConvertIDTo64Bit(object))
  local id=ctx.u64(digits)
  if not set_aside(ctx,skipped,digits) and pickup_class(ctx,id)=='collectable' then
   local entry=entry_of(ctx,id,'collectable','near',own_sector)
   if entry.distance>=0 and entry.distance<=M.BOT_COLLECT_LOOT_RANGE then
    entries[#entries+1]=entry
   end
  end
 end
 return entries
end

-- A copy of a table (the bookkeeping is changed on copies and written at the end).
local function copy(source)
 local out={}
 for key,value in pairs(source or {}) do
  out[key]=value
 end
 return out
end

M.reader{name='collect',order=20,read=function(ctx)
 ctx.collect_choice=nil
 ctx.collect_box=nil
 if not (ctx.has_ship and M.reading(ctx)) then
  return
 end
 local state=ctx.state
 local fresh=state.collect_mission~=ctx.mission.id
 local skipped=fresh and {} or copy(state.collect_skipped)
 local retries=fresh and {} or copy(state.collect_retries)
 local loot_until=not fresh and state.collect_loot_until or nil
 local window_opened=false
 -- a kill: the objective's fight target of the last reading, or the hunt's prey of a reading the hunt answered
 local hunted=type(state.hunt_prey)=='table' and state.hunt_prey.digits or nil
 local fought=not fresh and state.collect_fight_id or nil
 if fought and not exists(ctx,fought) then
  window_opened=true
 end
 if hunted and not exists(ctx,hunted) then
  window_opened=true
 end
 local own_sector,own_sector_id=sector_of(ctx,ctx.lua_id(ctx.ship))
 local drops,aside,boxes=objective_pickups(ctx,own_sector,skipped)
 -- an opened lockbox: one seen with locks at the last reading that has gone or reads 0 locks now
 local boxes_now={}
 for _,box in ipairs(boxes) do
  boxes_now[box.digits]=box
 end
 for digits in pairs(not fresh and state.collect_boxes or {}) do
  local locks
  local box=boxes_now[digits]
  if box then
   locks=box.locks
  elseif exists(ctx,digits) then
   locks=lockbox_reading(ctx,ctx.lua_id(digits))      -- no target any more (the objective moved on): still there?
  end
  if locks==0 or (box==nil and not exists(ctx,digits)) then
   window_opened=true
  end
 end
 if window_opened then
  loot_until=ctx.readings+M.BOT_COLLECT_LOOT_READINGS
 end
 -- every drop of the objective set aside: all of them again (the retry starts with the other way)
 if #drops==0 and #aside>0 then
  for _,entry in ipairs(aside) do
   skipped[entry.digits]=nil
   retries[entry.digits]=(retries[entry.digits] or 0)+1
   drops[#drops+1]=entry
  end
 end
 local choice=pick(drops,not fresh and state.collect_id or nil)
 local window=loot_until~=nil and ctx.readings<=loot_until
 local asked=M.BOT_COLLECT_OBJECTIVE_TYPES[ctx.objective_type or '']==true
 if choice==nil and own_sector~=nil and (window or asked) then
  choice=pick(near_drops(ctx,own_sector,own_sector_id,skipped),not fresh and state.collect_id or nil)
 end
 local open_boxes={}
 local box_entries={}
 for _,box in ipairs(boxes) do
  if box.locks~=0 then
   open_boxes[box.digits]=true
  end
  if not set_aside(ctx,skipped,box.digits) then
   box_entries[#box_entries+1]=box
  end
 end
 local box=pick(box_entries,not fresh and state.collect_box_id or nil)
 -- the fight target of this reading, for the next one
 local fight_id
 if ctx.kind=='object' and ctx.fight and ctx.target_id~='0' then
  fight_id=ctx.target_id
 end
 -- written at the end: a raise above leaves the bookkeeping as it was
 if fresh then
  state.collect_mission=ctx.mission.id
  state.collect_id=nil
  state.collect_box_id=nil
  state.collect_progress=nil
 end
 state.collect_skipped=skipped
 state.collect_retries=retries
 state.collect_loot_until=loot_until
 state.collect_fight_id=fight_id
 state.collect_boxes=open_boxes
 state.hunt_prey=nil       -- taken: the hunt's when sets it again whenever it is asked
 if choice then
  choice.retries=retries[choice.digits] or 0
  ctx.row_extra[#ctx.row_extra+1]='collect='..choice.digits..'/'..choice.class..'/'..choice.source
 end
 if box then
  ctx.row_extra[#ctx.row_extra+1]='box='..box.digits..'/'..tostring(box.locks)
 end
 ctx.collect_choice=choice
 ctx.collect_box=box
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- Acting.

-- The autopilot to the object (once; again when it is no longer on it).
local function autopilot_to(ctx,choice)
 local state=ctx.state
 if ctx.C.IsAutoPilotActive() and state.collect_follow==choice.digits then
  return false
 end
 state.collect_follow=choice.digits
 state.follow=nil      -- the approach rule's own: it asks again when it answers next
 ctx.env.StartAutoPilot(choice.lua)
 return true
end

-- A new drop to go for: its own counters (a retry starts with the other near way).
local function begin_drop(ctx,choice)
 local state=ctx.state
 if state.collect_id==choice.digits and state.collect_retry==choice.retries then
  return
 end
 state.collect_id=choice.digits
 state.collect_retry=choice.retries
 state.collect_way=(choice.retries%2==1) and 'throttle' or 'autopilot'
 state.collect_follow=nil
 state.collect_stalled=0
 state.collect_passes=0
 state.collect_last=nil
 state.collect_distance=nil
 state.collect_taps=0
end

-- Way 3: through the drop by the throttle keys, the magnet whenever no throttle key is due.
local function fly_through(ctx,choice)
 local state=ctx.state
 local distance=choice.distance
 local was=state.collect_distance
 state.collect_distance=distance
 local receding=was~=nil and distance>was+M.BOT_RECEDE
 if receding and distance>M.BOT_COLLECT_PASSED then
  state.collect_way='autopilot'
  state.collect_follow=nil
  state.collect_passes=state.collect_passes+1
  state.collect_stalled=0       -- the turn-back is a new pass (the passes count it)
  autopilot_to(ctx,choice)
  return 'turn_back taps='..state.collect_taps..' passes='..state.collect_passes
 end
 if ctx.C.IsAutoPilotActive() then
  ctx.env.StopAutoPilot()
  state.collect_follow=nil
 end
 if distance>M.BOT_COLLECT_TOUCH and not receding and state.collect_taps<M.BOT_TAPS then
  ctx.tap(M.BOT_KEY_ACCELERATE)
  state.collect_taps=state.collect_taps+1
  return 'through taps='..state.collect_taps
 end
 if receding and state.collect_taps>0 then
  ctx.tap(M.BOT_KEY_DECELERATE)
  state.collect_taps=state.collect_taps-1
  return 'brake taps='..state.collect_taps
 end
 ctx.tap(M.BOT_KEY_LOOTMAGNET)
 return 'magnet taps='..state.collect_taps
end

-- A drop: the autopilot, near it the magnet, then the throttle keys through it; set aside when it stalls.
function M.collect_drop(ctx)
 local state=ctx.state
 local choice=ctx.collect_choice
 begin_drop(ctx,choice)
 if state.collect_progress~=ctx.progress then      -- it worked (one counted): the stall count starts again
  state.collect_progress=ctx.progress
  state.collect_stalled=0
  state.collect_passes=0
 end
 local distance=math.floor(choice.distance)
 local name='collect '..choice.digits..' '
 local tail=choice.retries>0 and (' retry='..choice.retries) or ''
 ctx.guns(false)
 if choice.distance<0 or choice.distance>M.BOT_COLLECT_RANGE then
  state.collect_last=nil
  autopilot_to(ctx,choice)
  return name..'autopilot '..distance..tail
 end
 -- headway: nearer than at the last near reading by M.BOT_COLLECT_GAIN; without it the stall count grows
 local was=state.collect_last
 state.collect_last=choice.distance
 if was~=nil and choice.distance>was-M.BOT_COLLECT_GAIN then
  state.collect_stalled=state.collect_stalled+1
 elseif was~=nil then
  state.collect_stalled=0
 end
 if state.collect_stalled>=M.BOT_COLLECT_GIVE_UP or state.collect_passes>=M.BOT_COLLECT_PASSES then
  state.collect_skipped[choice.digits]=ctx.readings+M.BOT_COLLECT_RETRY
  local said='skip stalled='..state.collect_stalled..' passes='..state.collect_passes
  state.collect_id=nil
  if ctx.C.IsAutoPilotActive() then
   ctx.env.StopAutoPilot()
  end
  state.collect_follow=nil
  return name..said..' '..distance..tail
 end
 if state.collect_way=='autopilot' then
  -- asked once near it (from far it was asked already); off again on its own, it stopped short of the drop
  if state.collect_follow~=choice.digits then
   autopilot_to(ctx,choice)
   return name..'autopilot_in '..distance..tail
  end
  if ctx.C.IsAutoPilotActive() then
   ctx.tap(M.BOT_KEY_LOOTMAGNET)
   return name..'autopilot_in '..distance..' magnet'..tail
  end
  state.collect_way='throttle'      -- the autopilot stopped short of it
 end
 return name..fly_through(ctx,choice)..' '..distance..tail
end
M.collect_act=M.collect_drop

-- Whether a hostile is within fight range (the target of a fight, or the hunt's nearest enemy).
local function enemy_near(ctx)
 if ctx.kind=='object' and ctx.hostile and ctx.same_sector and ctx.distance>=0 and ctx.distance<=M.BOT_FIGHT_RANGE then
  return true
 end
 if ctx.kind=='place' and M.hunt_find and ctx.any(ctx.words,M.BOT_FIGHT_WORDS) then
  local prey=M.hunt_find(ctx)
  return prey~=nil and prey.distance<=M.BOT_FIGHT_RANGE
 end
 return false
end

M.rule{name='collect',order=290,
 when=function(ctx)
  local choice=ctx.collect_choice
  return ctx.has_ship and choice~=nil and choice.source=='objective'
 end,
 act=M.collect_drop}

M.rule{name='collect_loot',order=86,
 when=function(ctx)
  local choice=ctx.collect_choice
  if not (ctx.has_ship and choice~=nil and choice.source=='near') then
   return false
  end
  return not enemy_near(ctx)
 end,
 act=M.collect_drop}
