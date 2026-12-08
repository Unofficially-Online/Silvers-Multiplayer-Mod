-- Script ops of the test missions (MD tools/dev/native_gate_test_missions.xml, script TestMissions; plans by
-- tools/dev/test_missions.py; docs/TEST-MISSIONS.md). Test sessions only: the overlay carries this file when the session
-- sets native_gate_test_missions = true (native_gate_players.py).
--
--   {tick,'tm_offer',ID,SLOT,TAG[,AXIS[,KM[,SECONDS]]]}  CANONICAL (every client's plan, same tick and arguments): the galaxy is
--        signalled 'x4lan_tm_offer' inside slot SLOT's scope with the generation open (tools.session.slot_signal), so the
--        MD instance and the offer it makes are that slot's. AXIS '+x','-x','+z','-z','+y','-y' and KM: where the
--        mission's target lies from the player's ship (default +x, 8 km); SECONDS: the timer missions' time (90).
--   {tick,'tm_accept',ID,SLOT,TAG}            the owner's client only: its offer 'X4LAN tm ID TAG SLOT' accepted as the
--        stock briefing's Accept does (the offer's actor signalled 'accept'; a replayed click).
--   {tick,'tm_activate',ID,SLOT,TAG}          the owner's client only: that mission made the active one (the mission
--        manager's Set active; X4 makes the next one active when an active mission ends: storysat class 1).
--   {tick,'tm_drive',ID,SLOT,TAG}             CANONICAL: what the player does for the running step (its ship put at the
--        target), in slot SLOT's scope.
--   {tick,'tm_look'[,SLOT]}                   CANONICAL: every test mission (of SLOT; 0 or none: all) writes its state
--        and references (TESTMISSION ... state=look).
--   {tick,'tm_ping'[,SLOT]}                   CANONICAL: every running test mission (of SLOT) signals its player's object;
--        the listener registered on the object it holds answers (refs ping:heard, else ping:lost at the next look).
--   {tick,'tm_active'}                         this client's own read (scoped, as its HUD): its player's active mission,
--        that mission's owner slot (gate.mpp_owner: 0 nobody's) and name, in the op's result row
--        (UI_REPLAY_SCRIPT ... op=tm_active result=active=<id> owner=<k> name=<name>; active=none). Another player's
--        mission active on this client is the fault class of the 7 Dec hand test (storysat class 1).
--
-- A canonical op changes the world only through the MD (slot_signal), from plan arguments and the slot's ship (simulation
-- state, equal on every client), never from a client's own UI state.
local BOT = X4LAN_MISSION_BOT

local M = {}
X4LAN_TEST_MISSIONS = M

M.IDS = {approach_object = true, approach_area = true, enter_sector = true, quick = true, wait = true, timeout = true,
  destroy = true, protect = true, chain = true, shared_approach = true, deploy = true}
M.AXES = {['+x'] = true, ['-x'] = true, ['+z'] = true, ['-z'] = true, ['+y'] = true, ['-y'] = true}

-- The offer's name (the MD's $Name): the accept finds the offer by it.
function M.offer_name(id, tag, slot)
  return 'X4LAN tm ' .. tostring(id) .. ' ' .. tostring(tag) .. ' ' .. tostring(slot)
end

local function slot_ship(tools, slot)
  if not tools.slot_lua then
    return 0
  end
  local ok, lua_id = pcall(tools.slot_lua, slot)
  if ok and lua_id ~= nil then
    return lua_id
  end
  return 0
end

-- tm_offer's checks and the MD's arguments; nil and why on a refused entry.
function M.offer_args(e)
  local id, slot, tag = tostring(e[3] or ''), tonumber(e[4]), tostring(e[5] or 'a')
  if not M.IDS[id] then
    return nil, 'refused unknown_id=' .. id
  end
  if not slot or slot < 1 or slot > 8 or slot ~= math.floor(slot) then
    return nil, 'refused slot=' .. tostring(e[4])
  end
  if not tag:match('^[%w_]+$') then
    return nil, 'refused tag=' .. tag
  end
  local axis = e[6] ~= nil and tostring(e[6]) or '+x'
  -- enter_sector: a sector macro in place of the axis
  if not M.AXES[axis] and not (id == 'enter_sector' and axis:match('^[%w_]+_macro$')) then
    return nil, 'refused axis=' .. axis
  end
  local km = tonumber(e[7]) or 8
  local secs = tonumber(e[8]) or 90
  return {id = id, slot = slot, tag = tag, axis = axis, km = km, secs = secs}
end

local function signal(tools, slot, name, value, extra)
  if not (tools.session and tools.session.slot_signal) then
    return 'no_session'
  end
  return tostring(tools.session.slot_signal(slot, name, value, extra))
end

function M.offer(e, tools)
  local a, why = M.offer_args(e)
  if not a then
    return why
  end
  return signal(tools, a.slot, 'x4lan_tm_offer', a.slot, {a.id, a.tag, slot_ship(tools, a.slot), a.axis, a.km, a.secs}) ..
    ' tm_offer ' .. a.id .. ' ' .. a.tag .. ' slot=' .. a.slot
end

function M.accept(e, tools)
  local name = M.offer_name(e[3], e[5] or 'a', e[4])
  local ok, offer, actor = pcall(tools.missions.find_offer, name)
  if not ok or not actor then
    return 'no_offer ' .. name:gsub('%s+', '_')
  end
  tools.env.SignalObject(actor, 'accept', tools.env.ConvertStringToLuaID(offer))
  return 'accepted ' .. tostring(offer)
end

-- {tick,'tm_shared',ID,SLOT,TAG[,AXIS[,KM]]} CANONICAL: a step nobody owns (MD Shared: made in the probe's own frame,
-- no slot's scope), its target near slot SLOT's ship; tm_drive ID SLOT TAG puts slot SLOT's ship there.
function M.shared(e, tools)
  local a, why = M.offer_args(e)
  if not a then
    return why
  end
  return signal(tools, 1, 'x4lan_tm_shared', a.slot, {a.id, a.tag, slot_ship(tools, a.slot), a.axis, a.km}) ..
    ' tm_shared ' .. a.id .. ' ' .. a.tag .. ' slot=' .. a.slot
end

-- {tick,'tm_activate',ID,SLOT,TAG} the owner's client only: its test mission made the active one, as the mission
-- manager's "Set active" does (SetActiveMission, the missions family's capture as a click, run in that slot's scope).
function M.activate(e, tools)
  local name = M.offer_name(e[3], e[5] or 'a', e[4])
  local ok, id = pcall(tools.missions.find_mission, name)
  if not ok or not id then
    return 'no_mission ' .. name:gsub('%s+', '_')
  end
  return 'activated ' .. tostring(tools.C.SetActiveMission(id)) .. ' ' .. (tostring(id):gsub('ULL$', ''))
end

function M.drive(e, tools)
  local slot = tonumber(e[4]) or 1
  return signal(tools, slot, 'x4lan_tm_drive', slot, {tostring(e[3] or ''), tostring(e[5] or 'a')}) ..
    ' tm_drive ' .. tostring(e[3]) .. ' ' .. tostring(e[5] or 'a') .. ' slot=' .. slot
end

-- look and ping: the probe's own frame (no scope); each mission's cue answers in its owner's frame.
function M.look(e, tools)
  local slot = tonumber(e[3]) or 0
  return signal(tools, 1, 'x4lan_tm_look', slot, {}) .. ' tm_look slot=' .. slot
end

function M.ping(e, tools)
  local slot = tonumber(e[3]) or 0
  return signal(tools, 1, 'x4lan_tm_ping', slot, {}) .. ' tm_ping slot=' .. slot
end

function M.active(e, tools)
  local ok, id = pcall(function() return (tostring(tools.C.GetActiveMissionID()):gsub('ULL$', '')) end)
  if not ok then
    return 'active=? why=' .. tostring(id):sub(1, 60)
  end
  if id == '0' or id == '' then
    return 'active=none owner=- name=-'
  end
  local owner = tools.gate.mpp_owner and tonumber(tools.gate.mpp_owner(id)) or -1
  local name = '?'
  local okm, list = pcall(tools.missions.missions_now)
  if okm then
    for _, m in ipairs(list) do
      if (tostring(m.id):gsub('%D', '')) == id then
        name = m.name
      end
    end
  end
  return 'active=' .. id .. ' owner=' .. tostring(owner) .. ' name=' .. tostring(name):gsub('%s+', '_')
end

-- By hand (a person in a test session; the chat's /testmission, native_gate_chat.lua): each command is this client's click
-- (the UI replay's events family runs it on every client at its apply tick), a UI event X4LAN_TestMissions/<what> that
-- the MD's Hand cue turns into the same galaxy signals the script ops give. An offer made so is nobody's until its
-- player accepts it (the accept claims it, as for any offer):
--   /testmission                       the ids and the commands
--   /testmission ID [AXIS [KM]]         offer mission ID to this player (its target AXIS, KM km off the ship)
--   /testmission accept                 accept this player's test offers (or take one in the Mission Manager)
--   /testmission go ID [TAG]            the running step done for this player (the ship put at the target)
--   /testmission look | ping            every test mission's row (look), the listeners on the player (ping)
-- The probe hands its script tools over (M.bind) when the session starts.
function M.bind(tools)
  M.tools = tools
end

M.last_tag = {}

local function click(fn)
  local S = M.tools and M.tools.session
  if not (S and S.click) then
    return false, 'no_ui_replay'
  end
  return S.click(fn)
end

local function raise(what, params)
  return click(function() return AddUITriggeredEvent('X4LAN_TestMissions', what, params) end)
end

function M.ids_text()
  local ids = {}
  for id in pairs(M.IDS) do
    ids[#ids + 1] = id
  end
  table.sort(ids)
  return table.concat(ids, ', ')
end

function M.chat(rest, chat)
  local words = {}
  for w in tostring(rest or ''):gmatch('%S+') do
    words[#words + 1] = w
  end
  local cmd = (words[1] or ''):lower()
  local tools = M.tools
  if not tools then
    chat.notice('Test missions: the session has not started yet.')
    return false, 'testmission'
  end
  local slot = tonumber(tools.own_slot) or 1
  if cmd == '' or cmd == 'help' or cmd == 'list' then
    chat.notice('Test missions: /testmission <id> [axis km], /testmission accept, /testmission go <id>, /testmission look, /testmission ping. Ids: ' .. M.ids_text())
    return true, 'testmission'
  end
  if cmd == 'accept' then
    local n = 0
    for _, o in ipairs(tools.missions.offers()) do
      if o.actor and o.name:match('^X4LAN tm ') and o.name:match(' ' .. slot .. '$') then
        local ok = click(function() return tools.env.SignalObject(o.actor, 'accept', tools.env.ConvertStringToLuaID(o.id)) end)
        if ok then
          n = n + 1
        end
      end
    end
    chat.notice(n > 0 and ('Test missions: ' .. n .. ' accepted.') or 'Test missions: no test offer of yours to accept.')
    return true, 'testmission'
  end
  if cmd == 'look' or cmd == 'ping' then
    local ok, why = raise(cmd == 'look' and 'Look' or 'Ping', {slot = 0})
    chat.notice(ok and ('Test missions: ' .. cmd .. ' (rows in the log: TESTMISSION).') or ('Test missions: not now (' .. tostring(why) .. ').'))
    return ok, 'testmission'
  end
  if cmd == 'go' then
    local id = words[2] or ''
    local tag = words[3] or M.last_tag[id]
    if not M.IDS[id] or not tag then
      chat.notice('Test missions: /testmission go <id> [tag]: which mission? Ids: ' .. M.ids_text())
      return false, 'testmission'
    end
    local ok, why = raise('Drive', {slot = slot, id = id, tag = tag})
    chat.notice(ok and ('Test missions: ' .. id .. ' ' .. tag .. ': there.') or ('Test missions: not now (' .. tostring(why) .. ').'))
    return ok, 'testmission'
  end
  if not M.IDS[cmd] then
    chat.notice('Test missions: no mission ' .. cmd .. '. Ids: ' .. M.ids_text())
    return false, 'testmission'
  end
  local axis = words[2] or '+x'
  if not M.AXES[axis] then
    axis = '+x'
  end
  local km = tonumber(words[3]) or 8
  -- a tag of its own: the client's game time in tenths of a second (an earlier mission of the same id keeps its tag)
  local okt, now = pcall(function() return tools.C.GetCurrentGameTime() end)
  local tag = 'h' .. tostring(math.floor(((okt and tonumber(now)) or 0) * 10))
  local ship = slot_ship(tools, slot)
  local ok, why = raise('Offer', {slot = slot, id = cmd, tag = tag, ship = ship, axis = axis, km = km})
  if ok then
    M.last_tag[cmd] = tag
    chat.notice('Test mission ' .. cmd .. ' (' .. tag .. ') offered to you: /testmission accept, or take it in the Mission Manager.')
  else
    chat.notice('Test missions: not now (' .. tostring(why) .. ').')
  end
  return ok, 'testmission'
end

if BOT and BOT.op then
  BOT.op{name = 'tm_offer', canonical = true, call = M.offer}
  BOT.op{name = 'tm_accept', call = M.accept}
  BOT.op{name = 'tm_activate', call = M.activate}
  BOT.op{name = 'tm_drive', canonical = true, call = M.drive}
  BOT.op{name = 'tm_shared', canonical = true, call = M.shared}
  BOT.op{name = 'tm_look', canonical = true, call = M.look}
  BOT.op{name = 'tm_ping', canonical = true, call = M.ping}
  BOT.op{name = 'tm_active', scoped = true, call = M.active}
end


