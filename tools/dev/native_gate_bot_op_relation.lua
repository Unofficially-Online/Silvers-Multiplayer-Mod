-- Plan op 'relation' (a fixture of the mission sweep; the op registry of tools/dev/native_gate_mission_bot.lua):
--     {tick, 'relation', FACTION, VALUE, SLOT[, MODE]}
-- The standing of FACTION (a faction id such as 'argon', 'teladi', 'scaleplate') with the faction of the player under
-- test (slot SLOT, default 1) becomes VALUE, so that missions which need a standing are offered and can be taken
-- (the guild thread offers, the war intros, the Terran plot). It plays no step for the bot: it only lets the guild
-- or plot exist, like gm_force, and the sweep marks the runs that used it ('relation fixture').
--   VALUE  a relation as the engine keeps it, -1 .. 1 (the playbooks: guild threads at least -0.00064, Terran 0.01),
--          or the name of a stock relation range: 'neutral', 'dock', 'friend', 'member' or 'ally' (that range's
--          lower edge, as the stock scripts set a standing into a range).
--   MODE   'atleast' (the default): a standing above VALUE stays as it is, so a fixture never lowers what a
--          player earned (coop has one standing for every player); 'exact': VALUE whatever the standing was.
--
-- CANONICAL: the op is in every client's plan at the same tick, as the probe's own call. It decides only from its
-- arguments and the simulation's state (the owner of the slots' ships), and it changes the world only through MD:
-- a signal on the galaxy inside slot SLOT's scope with the generation open (tools.session.slot_signal, as gm_force),
-- which the cue Relation of tools/dev/native_gate_bot_op_relation.xml answers on every client alike.
--   Factions mode: inside slot k's scope faction.player is slot k's own faction (players/missions/mission_owners.h, the
--   mission's faction, C3), so only slot k's standing moves; the cue refuses when slot k's ship is not owned by it.
--   Coop: every slot is `player`, one standing for all. Without missions per player there is no scope for slots
--   2..N; when slot k's ship has the same owner as slot 1's (coop), the cue then runs in slot 1's frame instead,
--   which is the same faction. In factions mode that fallback would move slot 1's standing: it is refused.
-- Rows: the op's result in UI_REPLAY_SCRIPT, the cue's MT_RELATION (before and after, both directions).
local M = X4LAN_MISSION_BOT

M.RELATION_SIGNAL = 'x4lan_relation'
M.RELATION_LIMIT = 1.0      -- engine relations run from -1 to 1 (the UI shows -30 .. +30)
M.RELATION_MODES = {atleast = true, exact = true}
-- the stock ranges a named VALUE may take (their lower edges are read in MD, from the faction library)
M.RELATION_NAMES = {neutral = true, dock = true, friend = true, member = true, ally = true}

-- The plan entry's VALUE as the cue takes it: a number in range, or a known range name; nil and why not otherwise.
function M.relation_value(value)
 if type(value) == 'number' then
  if value ~= value or value < -M.RELATION_LIMIT or value > M.RELATION_LIMIT then
   return nil, 'value_out_of_range'
  end
  return value
 end
 if type(value) == 'string' and M.RELATION_NAMES[value] then
  return value
 end
 return nil, 'value_unknown'
end

-- The plan entry's FACTION: a faction id (lower case letters, digits, '_'), never a player faction itself.
function M.relation_faction(faction)
 if type(faction) ~= 'string' or not faction:match('^[a-z][a-z0-9_]*$') then
  return nil, 'faction_invalid'
 end
 if faction == 'player' or faction:match('^x4lan_player') then
  return nil, 'faction_is_a_player'
 end
 return faction
end

-- The owner of slot k's ship (simulation state, the same on every client), or nil.
local function slot_owner(tools, slot)
 local found, ship = pcall(tools.slot_lua, slot)
 if not found or ship == nil then
  return nil, nil
 end
 local read, owner = pcall(tools.env.GetComponentData, ship, 'owner')
 if not read then
  return ship, nil
 end
 return ship, owner
end

function M.relation_call(entry, tools)
 local slot = tonumber(entry[5]) or 1
 local faction, faction_why = M.relation_faction(entry[3])
 if not faction then
  return 'refused ' .. faction_why
 end
 local value, value_why = M.relation_value(entry[4])
 if value == nil then
  return 'refused ' .. value_why
 end
 local mode = entry[6] or 'atleast'
 if not M.RELATION_MODES[mode] then
  return 'refused mode_unknown'
 end
 if not (tools.session and tools.session.slot_signal) then
  return 'refused no_session'
 end
 local ship, owner = slot_owner(tools, slot)
 -- the ship goes to the cue, which checks that its owner is the faction it changes
 local extra = {faction, value, mode, ship}
 local summary = ' ' .. faction .. '=' .. tostring(value) .. ' ' .. mode .. ' slot=' .. slot
 local result = tools.session.slot_signal(slot, M.RELATION_SIGNAL, slot, extra)
 if result == 'no_missions_per_player' and slot ~= 1 then
  -- no scope for slot k: slot 1's frame changes the same standing only when both ships have one owner (coop)
  local _, first_owner = slot_owner(tools, 1)
  if owner == nil or owner ~= first_owner then
   return 'refused no_scope_own_faction' .. summary
  end
  result = tools.session.slot_signal(1, M.RELATION_SIGNAL, slot, extra)
  return result .. summary .. ' frame=1'
 end
 return result .. summary
end

M.op{name = 'relation', canonical = true, call = M.relation_call}
