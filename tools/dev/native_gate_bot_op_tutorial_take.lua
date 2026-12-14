-- Plan op tutorial_take (a fixture of the mission bot's op registry, tools/dev/native_gate_mission_bot.lua): the player
-- under test takes one of X4's in-game tutorials, and the row says what the tutorial's first steps need.
--
--     {tick, 'tutorial_take', TUTORIAL, SLOT, GIVE, VIA}
--   TUTORIAL  the tutorial's script: 'Tutorial_flight', 'tutorial_flight' or the catalogue id 'tutorial:tutorial_flight'
--   SLOT      the player under test (default 1)
--   GIVE      1 (or true): before the take, the consumables the tutorial checks at its start go into that player's ship or
--             suit (satellites for Tutorial_deploy, resource probes for Tutorial_mining, the object scanner software
--             for Tutorial_captureship); default 0. A plan from Python writes 1: mission_matrix.lua turns True into the
--             Lua name True, which is nil
--   VIA       'accept' (default): the tutorial's cue Tutorial is signalled, as the stock briefing's accept does it;
--             'start': player.entity is signalled 'start' with the tutorial's cue Start, the cue's other condition
--
-- Why a fixture of its own (stock MD of 9.00, base/md/tutorial_*.xml): every in-game tutorial is a STATIC tree (one per
-- session, not one per player). Its cue Trigger offers it (actor player.computer, missiontype.tutorial); the stock map
-- leaves tutorial offers out of its lists, and the briefing accept listens only inside a 'mission' conversation with
-- the ship computer, which the mod's ConversationStart refuses. chain_take never takes such an offer (it existed at
-- offers_mark, and a bare 'accept' is heard by nobody). No stock Lua sends the 'start' signal. So the take is made in
-- MD (tools/dev/native_gate_bot_op_tutorial_take.xml, cue TutorialTake).
--
-- CANONICAL: in every client's plan at the same tick. It decides only from its arguments and the simulation, and
-- changes the world only through MD: a galaxy signal inside slot SLOT's scope with the generation open
-- (tools.session.slot_signal, as gm_force does), so the MD instance is that player's and `player` there is that player
-- on every client. The MD reads the simulation only (the cues' states, the player's ship), the same on every client.
--
-- The tutorial's tree for slot SLOT (missions per player): the tutorial is one static tree, and the gate enters a
-- slot's scope only for frames of cues that slot owns. So, right after the take, the op claims the mission the take
-- made (its cue Start, the root of the tree) for slot SLOT with gate.mpp_claim, as the core claims the offer of a
-- replayed accept (M.tutorial_claim below). Every later frame of the tutorial (its steps, its Abort_* checks on
-- player.ship, PlayerDied on player.entity) then runs as that player, and the mission is in that player's lists only.
-- Slot 1 claims too (no scope, the list rule only), as slot 1's accepts do.
--
-- Side effects of the stock cue Tutorial (not ours, not avoidable without changing the tutorial): it runs
-- cancel_conversation actor=$Guide, and $Guide is the player.computer that the cue Trigger saw when it made the offer,
-- slot 1's in a session. A take for any slot therefore ends a conversation slot 1 has open with its ship computer.
-- Its remove_help all / show_help are UI with no player filter. The claim on Start stays after the tutorial ends: the
-- stock Cleanup resets Trigger, and its next offer (with $Guide) is made in the claiming slot's scope.
--
-- Rows: the op's own UI_REPLAY_SCRIPT row (result '<signalled> <Script> slot=K give=G via=V claim=1 mission=ID
-- owner=K'); MD MT_TUTORIAL_TAKE result=taken|unknown|active|busy|no_offer with the needs at the take, and 3 s later
-- MT_TUTORIAL_BEGUN result=begun|not_begun (the tutorial's own start checks abort it when a need is missing).
local M = X4LAN_MISSION_BOT

local TUTORIAL_SIGNAL = 'x4lan_tutorial_take'
local DEFAULT_SLOT = 1
-- GetMissionDetails(i): its sixth answer is the mission's main type, 'tutorial' for X4's tutorials (missiontype.tutorial)
local MISSION_DETAILS_MAIN_TYPE = 6
local TUTORIAL_MAIN_TYPE = 'tutorial'

-- The in-game tutorials of the base game (the script names of base/md/tutorial_*.xml that have an offer and a cue
-- Tutorial; Tutorial_global has neither). The MD file names the same list with the cues.
M.TUTORIAL_SCRIPTS = {
 'Tutorial_boarding',
 'Tutorial_captureship',
 'Tutorial_crew',
 'Tutorial_deploy',
 'Tutorial_flight',
 'Tutorial_inputdev',
 'Tutorial_map',
 'Tutorial_map_advanced',
 'Tutorial_map_missions',
 'Tutorial_map_trading',
 'Tutorial_mining',
 'Tutorial_modes',
 'Tutorial_platform',
 'Tutorial_resupply',
 'Tutorial_spacesuit',
 'Tutorial_stations_building',
 'Tutorial_stations_operations',
 'Tutorial_stations_shipyard',
}

M.TUTORIAL_VIAS = {accept = true, start = true}

-- The script name of a tutorial argument ('tutorial:tutorial_flight', 'tutorial_flight', 'Tutorial_flight'), or nil.
function M.tutorial_script(argument)
 if type(argument) ~= 'string' then
  return nil
 end
 local stem = argument:gsub('^tutorial:', ''):lower()
 local script = 'T' .. stem:sub(2)
 for _, known in ipairs(M.TUTORIAL_SCRIPTS) do
  if known == script then
   return script
  end
 end
 return nil
end

-- The mission list as X4 keeps it, not the per-slot list this client's menus show: the session's stock readers when
-- the missions-per-player wrapper replaced the globals (core S.stock), else the globals (then the stock ones). The
-- same on every client: X4's missions are the simulation's.
local function mission_readers(tools)
 local stock = tools.session and tools.session.stock
 if stock and stock.GetNumMissions and stock.GetMissionDetails then
  return stock.GetNumMissions, stock.GetMissionDetails
 end
 local env = tools.env or {}
 return env.GetNumMissions, env.GetMissionDetails
end

-- A mission ID as decimal text (GetMissionDetails answers a number, a 64-bit cdata or a Lua ID).
local function decimal_id(id)
 if type(id) == 'number' then
  -- a large ID as a number would print in exponent form
  return string.format('%.0f', id)
 end
 return tostring(id):match('(%d+)') or '0'
end

-- The decimal IDs of every running tutorial mission (main type 'tutorial'), as a set.
function M.tutorial_missions(tools)
 local count_missions, mission_details = mission_readers(tools)
 local found = {}
 if not (count_missions and mission_details) then
  return found
 end
 for index = 1, tonumber(count_missions()) or 0 do
  local details = {mission_details(index)}
  if tostring(details[MISSION_DETAILS_MAIN_TYPE]) == TUTORIAL_MAIN_TYPE then
   found[decimal_id(details[1])] = true
  end
 end
 return found
end

-- Missions per player (src/native/engine/players/missions/mission_owners.h): the tutorial's tree becomes slot k's, as a
-- replayed accept makes an offer's tree its slot's. The tutorial's mission is its cue Start (create_mission cue=Start,
-- the offer's cue too), the root of the whole static tree: claimed for slot k by its runtime ID (gate.mpp_claim, what
-- the core does for SignalObject(actor, 'accept', offer)), every later frame of Tutorial_Init, the steps, the
-- Abort_* checks and PlayerDied enters slot k's scope, and the mission is in slot k's lists only. The mission is the
-- one tutorial mission that was not there before the take (a refused take makes none; another running one makes the
-- take 'busy'). The claim comes right after the take's signal, in the same probe call: the take's own frame (the cue
-- Tutorial's actions, create_mission among them) ran inside slot k's scope already, and no other frame of the tree
-- runs before the claim. Decided from the mission list and the gate's owner table only, both the same on every
-- client; the table rides a hot join's package. Returns 'claim=1 mission=ID owner=K' or why not.
function M.tutorial_claim(tools, slot, before)
 local made = {}
 for mission in pairs(M.tutorial_missions(tools)) do
  if not before[mission] then
   made[#made + 1] = mission
  end
 end
 if #made == 0 then
  return 'claim=no_mission'
 end
 if #made > 1 then
  return 'claim=ambiguous missions=' .. #made
 end
 local mission = made[1]
 local gate = tools.gate
 if not (gate and gate.mpp_claim and gate.mpp_owner) then
  return 'claim=no_missions_per_player mission=' .. mission
 end
 local claimed = gate.mpp_claim(slot, mission) == 1
 local owner = gate.mpp_owner(mission)
 return 'claim=' .. (claimed and 1 or 0) .. ' mission=' .. mission .. ' owner=' .. tostring(owner)
end

M.op{name = 'tutorial_take', canonical = true,
 call = function(entry, tools)
  local script = M.tutorial_script(entry[3])
  if not script then
   return 'unknown_tutorial ' .. tostring(entry[3])
  end
  local slot = tonumber(entry[4]) or DEFAULT_SLOT
  local give = entry[5] == true or tonumber(entry[5]) == 1
  local via = entry[6] or 'accept'
  if not M.TUTORIAL_VIAS[via] then
   return 'unknown_via ' .. tostring(via)
  end
  local giveFlag = give and 1 or 0
  local values = {script, giveFlag, via, tools.slot_lua(slot)}
  local before = M.tutorial_missions(tools)
  local done = tools.session.slot_signal(slot, TUTORIAL_SIGNAL, slot, values)
  local result = done .. ' ' .. script .. ' slot=' .. slot .. ' give=' .. giveFlag .. ' via=' .. via
  if done ~= 'signalled' then
   return result
  end
  return result .. ' ' .. M.tutorial_claim(tools, slot, before)
 end}
