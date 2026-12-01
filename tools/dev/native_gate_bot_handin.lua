-- The item hand-in (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; order 95: after the hunt (90),
-- before the guidance flight (place 100) and the undock rule (200)): a mission that wants inventory items handed to a
-- person (GM_BringItems: md RML_Deliver_Inventory; the playbook gm_GM_BringItems_1 and the backlog item 'handin').
-- What the built-ins did with it (playbook, 23 Nov): they gave 12 items once (BOT_GIVE_DEFAULT + spare: the acquire
-- objective has no progress bar) where the mission wants 1..30; they flew the guidance of the acquire objective, which
-- has nowhere to go; they never docked for a person target (the delivery NPC becomes the target once the station is at
-- nearby attention); they undocked when the target turned from the station into its NPC; and in the conversation they
-- took the 'Deliver...' sub-list (page 30135 id 120: with items held the RML always offers two choices, the batch one
-- and 'amount x ware') and then dropped the talk, so the hand-in itself was never chosen.
-- This rule plays it as a person does:
--  * the full amount: the objective's text is X4's own count ('<ware> (<held> / <still wanted>)', page 30004 id 1053),
--    the progress bar (maximum - current) the fallback; held from the player's inventory (GetPlayerInventory, the
--    player's own in multiplayer: native_gate_ui_inventory_core.lua answers it per slot), else from the text's count.
--    Short: the BotGive cheat for the shortfall (plus M.BOT_GIVE_SPARE), then M.BOT_TRY_READINGS readings for the
--    inventory to show it, then again if still short, at most M.BOT_HANDIN_GIVES times per ware and mission;
--  * the acquire objective (objective type 'acquire_ware', or the text's count short at a place): the gift and a wait,
--    no guidance flight (the ship stays docked where it is);
--  * a person target: its container (GetContextByClass); a station: the autopilot to it while out of docking range,
--    then the docking flight (ctx.start_docking: K.dock_fly + the DockKit cheat); docked there the ship stays (the
--    undock rule is never reached) and talks; after M.BOT_HANDIN_DOCK_TRIES flights that did not dock it talks over
--    the comm (the RML has no distance check: 'TODO check if NPC is close enough'); a container that is no station:
--    the autopilot to it while farther than M.BOT_NEAR_RANGE, then the comm; docked at another container (the ship's
--    own parent, read first: K.dock_fly reports 'docked' when the ship is docked anywhere, so the docking flight's
--    docked_at can name a station the ship is not at): UndockPlayerShip first, then the flight;
--  * a station target the ship is docked at (the docking flight's docked_at): the station's people in turn;
--  * the talk (StartConversationFromMenu 'default', SelectDialogOption, CancelConversation: the conversation family,
--    captured): the option that names the ware, in the 'Deliver...' sub-list the batch option ('hand over all',
--    1002/3000413) after it; 'Deliver...' and 'More' (1002/12025) open the list and the talk stays on the next
--    reading; no hand-in option after M.BOT_TRY_READINGS readings: the talk ends and the next person is asked; after a
--    choice the talk is closed on the next reading. A choice that left the objective where it was (feedback): the
--    next talk takes the batch option first. Everybody asked without a hand-in: after M.BOT_HANDIN_RETALK readings
--    they are asked again; a new objective text or count asks them again at once.
-- Scope: X4's objective type decides when it names one: only 'deliver' and 'acquire_ware' (M.BOT_HANDIN_OBJECTIVES;
-- the Lua value is the MD action's name, as 'usespacesuit' for objective.usespacesuit in the stock transporter menu)
-- are taken, whatever the mission's type words; a talk-to, fly-to or dock step of a delivery mission is left to the
-- npc, approach and station rules. Only when X4 names no objective type do the type words (deliver, restock, trade)
-- decide, and then the objective's text must carry X4's count '(n / m)' or name a wanted item.
-- Not taken (left to the built-ins): missions that want cargo wares (the station rule sells them), missions without
-- an item, a place objective that is no acquire objective (the guidance flight), a station target not docked at yet
-- (the station rule docks), the other objective types, and without one the missions outside the type words above.
-- Why order 95: the acquire objective is a place objective (no target), so it must answer before the guidance flight
-- (place 100); docked at the person's station with the person as the target it must answer before the undock rule
-- (200), which would leave the station; the hunt (90) is for fight missions only and never meets a hand-in.
-- Lockstep: every world-changing call is a captured one (AddUITriggeredEvent for BotGive and DockKit, StartAutoPilot,
-- StopAutoPilot, UndockPlayerShip as the undock rule calls it, the docking flight's RequestDockAt, the conversation
-- family's StartConversationFromMenu, SelectDialogOption, CancelConversation); GetPlayerInventory, GetContextByClass, GetDialogOption, ReadText and
-- GetNPCs only read. Multiplayer: the RML's counts read player.entity (the mission owner's entity must answer).
-- Rows: action=handin_... (give, wait, undock, dock, autopilot, talk start/wait/choice/end, retalk, nobody_left).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

pcall(ffi.cdef,'typedef uint64_t UniverseID;')
pcall(ffi.cdef,'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);')

M.BOT_HANDIN_GIVES=4        -- gifts per ware and mission at most (the core's first one not counted)
M.BOT_HANDIN_DOCK_TRIES=2   -- docking flights for a person's station before the comm talk
M.BOT_HANDIN_RETALK=6       -- readings with everybody asked before they are asked again
-- X4's objective types (GetActiveObjectiveType) of a hand-in and the case of each: the RML's objective.deliver and
-- objective.acquire_ware ('acquireware' kept in case X4 drops the underscore).
M.BOT_HANDIN_OBJECTIVES={deliver='deliver',acquire_ware='acquire',acquireware='acquire'}
M.BOT_HANDIN_UNDOCK_WAIT=3  -- readings between two undock requests while the ship leaves another station
-- The texts of the stock conversation (readtext page, id): the sub-list, its batch choice and its 'More'. Only these
-- and the options that name a wanted ware are ever chosen (never 'Back' or 'Leave').
M.BOT_HANDIN_TEXT={deliver={30135,120},batch={1002,3000413},more={1002,12025}}

local function text_of(ctx,key)
 local ref=M.BOT_HANDIN_TEXT[key]
 if not ctx.env.ReadText then
  return nil
 end
 local ok,text=pcall(ctx.env.ReadText,ref[1],ref[2])
 return ok and text and tostring(text) or nil
end

-- The wares of this mission: {items={...}, cargo=<number>}.
local function split(ctx)
 local items={}
 local cargo=0
 for _,w in ipairs(ctx.wares or {}) do
  if w.inventory then
   items[#items+1]=w
  else
   cargo=cargo+1
  end
 end
 return items,cargo
end

local function ware_name(ctx,ware)
 local ok,name=pcall(ctx.env.GetWareData,ware,'name')
 return ok and name and tostring(name) or nil
end

-- X4's own count in the objective's text: '<ware> (<held> / <still wanted>)'; nil, nil without one.
function M.handin_text_count(text)
 local held,total=tostring(text or ''):match('%((%d+)%s*/%s*(%d+)%)%s*$')
 return tonumber(held),tonumber(total)
end

-- What is still wanted of an item and what is held: {ware, name, wanted, held (nil: unknown)}.
function M.handin_need(ctx,w,count_items)
 local name=ware_name(ctx,w.ware)
 local held_text,total_text=M.handin_text_count(ctx.text)
 local mine=total_text and (count_items==1 or (name and tostring(ctx.text):find(name,1,true)))
 local wanted=w.amount
 if mine then
  wanted=total_text
 elseif (ctx.maximum or 0)>0 then
  wanted=ctx.maximum-ctx.current
 end
 local held
 if ctx.env.GetPlayerInventory then
  local ok,inventory=pcall(ctx.env.GetPlayerInventory)
  if ok and type(inventory)=='table' then
   local entry=inventory[w.ware]
   held=type(entry)=='table' and tonumber(entry.amount) or 0
  end
 end
 if held==nil and mine then
  held=held_text
 end
 return {ware=w.ware,name=name,wanted=wanted,held=held,inventory=true}
end

-- The gift of what is short; nil when nothing is given this reading.
local function give_short(ctx,needs)
 local state=ctx.state
 state.handin_gives=state.handin_gives or {}
 if ctx.given then                     -- the core gave this reading: wait for it to show
  state.handin_gave_at=ctx.readings
  return nil
 end
 if state.handin_gave_at and ctx.readings-state.handin_gave_at<M.BOT_TRY_READINGS then
  return nil
 end
 local parts={}
 for _,n in ipairs(needs) do
  local count=state.handin_gives[n.ware] or 0
  local given_before=state.given and state.given[n.ware]
  local short=n.held~=nil and n.held<n.wanted
  local first=n.held==nil and not given_before and count==0
  if (short or first) and n.wanted>0 then
   if count>=M.BOT_HANDIN_GIVES then
    parts[#parts+1]='give_limit '..n.ware
   else
    local amount=n.wanted-(n.held or 0)+M.BOT_GIVE_SPARE
    state.handin_gives[n.ware]=count+1
    ctx.cheat('BotGive',{ship=ctx.lua_id(ctx.own_ship()),ware=n.ware,amount=amount,inventory=true})
    parts[#parts+1]='give '..n.ware..'='..amount..' held='..tostring(n.held or '?')..' wanted='..n.wanted
    state.handin_gave_at=ctx.readings
   end
  end
 end
 return #parts>0 and table.concat(parts,' ') or nil
end

-- The container of a person (a station, a ship): {id (digits), u64, lua, class}, or nil.
local function container_of(ctx,npc)
 local ok,container=pcall(ctx.C.GetContextByClass,npc,'container',false)
 if not ok or container==nil or tonumber(container)==0 then
  return nil
 end
 local digits=ctx.plain(container)
 local id=ctx.u64(digits)
 local class='container'
 if ctx.C.IsComponentClass(id,'station') then
  class='station'
 elseif ctx.C.IsComponentClass(id,'ship') then
  class='ship'
 end
 return {id=digits,u64=id,lua=ctx.lua_id(digits),class=class}
end

-- The distance from the player's ship to an object, -1 in another sector.
local function distance_to(ctx,id,lua)
 local ok,there=pcall(ctx.env.GetComponentData,lua,'sectorid')
 local ok2,here=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 if ok and ok2 and there~=nil and tostring(there)==tostring(here) then
  return ctx.C.GetDistanceBetween(ctx.ship,id)
 end
 return -1
end

-- The container the player's ship sits in (digits), or nil when X4 does not say.
local function parent_of(ctx)
 local ok,parent=pcall(ctx.C.GetContextByClass,ctx.ship,'container',false)
 if not ok or parent==nil or tonumber(parent)==0 then
  return nil
 end
 return ctx.plain(parent)
end

-- Docked at this container: the ship's own parent first; the docking flight's docked_at only when the parent cannot
-- be read (K.dock_fly ends with 'docked' when the ship is docked anywhere, not only at the station it was sent to).
local function docked_at(ctx,digits)
 if not ctx.is_docked() then
  return false
 end
 local parent=parent_of(ctx)
 if parent then
  return parent==digits
 end
 return ctx.state.docked_at==digits
end

-- The objective's text carries X4's count or names one of these items (the hand-in test without an objective type).
local function text_names_items(ctx,items)
 local held,total=M.handin_text_count(ctx.text)
 if held and total then
  return true
 end
 local text=tostring(ctx.text or '')
 for _,w in ipairs(items) do
  local name=ware_name(ctx,w.ware)
  if name and name~='' and text:find(name,1,true) then
   return true
  end
 end
 return false
end

-- The case of this reading: 'acquire', 'person' or 'docked'; nil when the rule stands aside.
function M.handin_case(ctx)
 if not ctx.has_ship then
  return nil
 end
 local items,cargo=split(ctx)
 if #items==0 or cargo>0 then
  return nil
 end
 local objective=ctx.objective_type or ''
 if objective~='' then
  -- X4 names the step: only its hand-in steps (a talk-to or dock step of a delivery is another rule's)
  local kind=M.BOT_HANDIN_OBJECTIVES[objective]
  if not kind then
   return nil
  end
  if kind=='acquire' then
   return 'acquire'
  end
 else
  local by_type=ctx.any(ctx.words or {},M.BOT_HANDIN_WORDS)
  if not by_type or not text_names_items(ctx,items) then
   return nil
  end
 end
 if ctx.kind=='place' then
  local held,total=M.handin_text_count(ctx.text)
  if held and total and held<total then
   return 'acquire'
  end
  return nil
 end
 if ctx.kind~='object' then
  return nil
 end
 if ctx.class=='npc' then
  return 'person'
 end
 if ctx.class=='station' and docked_at(ctx,ctx.target_id) then
  return 'docked'
 end
 return nil
end

-- The hand-in choice among the dialog's options: {index, kind ('ware', 'batch', 'list'), text}, or nil.
local function pick(ctx,needs,stage,batch_first)
 local deliver=text_of(ctx,'deliver')
 local batch=text_of(ctx,'batch')
 local more=text_of(ctx,'more')
 local options={}
 for i=1,6 do
  local ok,text,selectable=pcall(ctx.env.GetDialogOption,i)
  text=ok and tostring(text or '') or ''
  if text~='' and selectable then
   options[#options+1]={index=i,text=text}
  end
 end
 local function by_ware()
  for _,o in ipairs(options) do
   for _,n in ipairs(needs) do
    if n.name and o.text:find(n.name,1,true) then
     return {index=o.index,kind='ware',text=n.name}
    end
   end
  end
 end
 local function by_text(wanted,kind)
  if not wanted then
   return nil
  end
  for _,o in ipairs(options) do
   if o.text==wanted then
    return {index=o.index,kind=kind,text=o.text}
   end
  end
 end
 local found
 if stage=='list' then
  if batch_first then
   found=by_text(batch,'batch') or by_ware()
  else
   found=by_ware() or by_text(batch,'batch')
  end
  return found or by_text(more,'list')
 end
 return by_ware() or by_text(deliver,'list')
end

-- One reading of a talk under way: its text, or nil when the talk ended (the next person is asked).
local function talking(ctx,needs,epoch)
 local state=ctx.state
 local talk=state.handin_talk
 if talk.stage=='given' then
  state.handin_talk=nil
  if epoch==talk.epoch then
   state.handin_fails=(state.handin_fails or 0)+1   -- the choice moved nothing: the other choice first next time
  end
  local ok,text=pcall(ctx.env.GetDialogOption,1)
  if ok and text and tostring(text)~='' then
   ctx.env.CancelConversation()
   return 'handin talk end npc='..talk.npc..' moved='..tostring(epoch~=talk.epoch)
  end
  return nil
 end
 local found=pick(ctx,needs,talk.stage,(state.handin_fails or 0)%2==1)
 if found then
  ctx.env.SelectDialogOption(found.index)
  talk.wait=0
  if found.kind=='list' then
   talk.stage='list'
   return 'handin talk choice='..found.index..' list'
  end
  talk.stage='given'
  talk.epoch=epoch
  return 'handin talk choice='..found.index..' '..found.kind..'='..ctx.word(found.text)
 end
 talk.wait=talk.wait+1
 if talk.wait<M.BOT_TRY_READINGS then
  return 'handin talk wait npc='..talk.npc..' stage='..talk.stage
 end
 ctx.env.CancelConversation()
 state.handin_talk=nil
 return nil
end

-- Talk to the first of these people not asked in this epoch (the comm call of the stock menus).
local function talk_to(ctx,people,needs,epoch,how)
 local state=ctx.state
 if state.handin_epoch~=epoch then
  state.handin_epoch=epoch
  state.handin_talked={}
  state.handin_idle=0
 end
 state.handin_talked=state.handin_talked or {}
 if state.handin_talk then
  local row=talking(ctx,needs,epoch)
  if row then
   return row
  end
 end
 for _,npc in ipairs(people) do
  local id=ctx.plain(ctx.env.ConvertIDTo64Bit(npc))
  if not state.handin_talked[id] then
   state.handin_talked[id]=true
   state.handin_talk={npc=id,stage='top',wait=0}
   state.handin_idle=0
   ctx.env.StartConversationFromMenu('default',npc)
   return 'handin talk start npc='..id..(how and ' '..how or '')
  end
 end
 state.handin_idle=(state.handin_idle or 0)+1
 if state.handin_idle>=M.BOT_HANDIN_RETALK then
  state.handin_talked={}
  state.handin_idle=0
  return 'handin retalk'
 end
 return 'handin talk nobody_left'
end

-- Docked at another container than the person's: undock (the captured UndockPlayerShip), asked again every
-- M.BOT_HANDIN_UNDOCK_WAIT readings while the ship is still docked.
local function undock_elsewhere(ctx,container)
 local state=ctx.state
 local here=parent_of(ctx) or tostring(state.docked_at or '?')
 local words='from='..here..' for='..container.class..'='..container.id
 state.docked_at=nil
 state.handin_follow=nil
 ctx.guns(false)
 local last=state.handin_undock_at
 if last and ctx.readings-last<M.BOT_HANDIN_UNDOCK_WAIT then
  return 'handin undocking '..words
 end
 state.handin_undock_at=ctx.readings
 local answer=X4LAN_MISSION_BOT.undock(ctx)
 return 'handin undock '..words..' answer='..(answer~=nil and ffi.string(answer) or 'nil')
end

-- A person's container: fly there, dock, then talk.
local function person(ctx,needs,epoch)
 local state=ctx.state
 local container=container_of(ctx,ctx.target)
 local people={ctx.target_lua}
 if not container or container.id==ctx.plain(ctx.ship) then
  ctx.settle()
  return talk_to(ctx,people,needs,epoch,nil)
 end
 if docked_at(ctx,container.id) then
  state.docked_at=container.id          -- docked where the person is: the undock rule does not answer (this one does)
  ctx.settle()
  return talk_to(ctx,people,needs,epoch,'docked='..container.id)
 end
 if ctx.is_docked() then
  return undock_elsewhere(ctx,container)
 end
 state.handin_undock_at=nil
 local distance=distance_to(ctx,container.u64,container.lua)
 local dockable=container.class=='station'
 local range=dockable and M.BOT_DOCK_RANGE or M.BOT_NEAR_RANGE
 if dockable and (state.handin_docks or 0)>=M.BOT_HANDIN_DOCK_TRIES then
  ctx.settle()
  return talk_to(ctx,people,needs,epoch,'comm docks='..state.handin_docks)
 end
 if distance<0 or distance>=range then
  ctx.guns(false)
  if not ctx.C.IsAutoPilotActive() or state.handin_follow~=container.id then
   state.handin_follow=container.id
   ctx.env.StartAutoPilot(container.lua)
   return 'handin autopilot '..container.class..'='..container.id..' distance='..math.floor(distance)
  end
  return 'handin flying '..container.class..'='..container.id..' distance='..math.floor(distance)
 end
 state.handin_follow=nil
 if not dockable then
  ctx.settle()
  return talk_to(ctx,people,needs,epoch,'comm '..container.class..'='..container.id)
 end
 ctx.settle()
 state.handin_docks=(state.handin_docks or 0)+1
 return 'handin dock station='..container.id..' try='..state.handin_docks..' '..ctx.start_docking(container.id)
end

-- The person of this rule's own talk, for ctx.talking_with (the module's TALKERS).
M.talker{name='handin',with=function(ctx)
 local talk=type(ctx.state)=='table' and ctx.state.handin_talk or nil
 return talk and talk.npc or nil
end}

M.rule{name='handin',order=95,
 when=function(ctx)
  local case=M.handin_case(ctx)
  ctx.handin_case=case
  return case~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  if state.handin_mission~=ctx.mission.id then  -- per mission: gifts, docking tries, the talk
   state.handin_mission=ctx.mission.id
   state.handin_gives={}
   state.handin_gave_at=nil
   state.handin_docks=0
   state.handin_talk=nil
   state.handin_talked={}
   state.handin_epoch=nil
   state.handin_fails=0
   state.handin_follow=nil
   state.handin_undock_at=nil
  end
  local items=split(ctx)
  local needs={}
  local held_words={}
  for _,w in ipairs(items) do
   local n=M.handin_need(ctx,w,#items)
   needs[#needs+1]=n
   held_words[#held_words+1]=tostring(n.held)
  end
  local epoch=tostring(ctx.text)..'|'..tostring(ctx.progress)..'|'..table.concat(held_words,',')
  local gift=give_short(ctx,needs)
  local case=ctx.handin_case or M.handin_case(ctx)
  local action
  if case=='acquire' then
   if ctx.C.IsAutoPilotActive() then
    ctx.env.StopAutoPilot()
   end
   ctx.guns(false)
   local parts={}
   for _,n in ipairs(needs) do
    parts[#parts+1]=n.ware..'='..tostring(n.held or '?')..'/'..n.wanted
   end
   action='handin acquire '..table.concat(parts,' ')
  elseif case=='person' then
   action=person(ctx,needs,epoch)
  else
   state.docked_at=ctx.target_id        -- docked at the station target: the undock rule does not answer
   ctx.settle()
   action=talk_to(ctx,ctx.env.GetNPCs(ctx.u64(ctx.target)) or {},needs,epoch,'station='..ctx.target_id)
  end
  if gift then
   action=action..' '..gift
  end
  return action
 end}
