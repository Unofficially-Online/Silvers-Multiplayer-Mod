-- The spacesuit's tools for the mission bot's suit rule (tools/dev/native_gate_bot_suit.lua): functions only, no
-- rule. A suit's tools are primary weapons in weapon groups, as a ship's guns are (the stock tutorial_spacesuit.xml:
-- "Try out other spacesuit upgrades by changing your primary weapon"; the repair laser, the hand lasers, the bomb
-- launcher), and a person picks one in the suit's ship menu (menu_docked.lua's weapon rows: SetWeaponGroup puts a
-- weapon into a group, SetDefensibleActiveWeaponGroup makes a group the active one, SetAmmoOfWeapon picks the
-- launcher's bombs) or with the group keys (SELECT_PRIMARY_WEAPONGROUP_n, CYCLE_NEXT_ACTIVE_WEAPON_AMMO). All of them
-- are the UI replay's weapons family (src/native/engine/presentation/ui/replay/ui_replay.h: the three calls are hooked and replayed
-- in the player's scope, the keys ride the stock record); everything else here only reads. The items a job needs
-- come from the bot's BotGive cheat (MD cue BotGive in native_gate_ui_replay.xml: items into this player's inventory,
-- before the suit is made from it).
local M = X4LAN_MISSION_BOT
local ffi = require('ffi')

for _, line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { bool primary; uint32_t idx; } UIWeaponGroup;',
  'size_t GetNumUpgradeSlots(UniverseID destructibleid, const char* macroname, const char* upgradetypename);',
  'UniverseID GetUpgradeSlotCurrentComponent(UniverseID destructibleid, const char* upgradetypename, size_t slot);',
  'uint32_t GetNumWeaponGroupsByWeapon(UniverseID defensibleid, UniverseID weaponid);',
  'uint32_t GetWeaponGroupsByWeapon(UIWeaponGroup* result, uint32_t resultlen, UniverseID defensibleid, ' ..
   'UniverseID weaponid);',
  'uint32_t GetDefensibleActiveWeaponGroup(UniverseID defensibleid, bool primary);',
  'void SetDefensibleActiveWeaponGroup(UniverseID defensibleid, bool primary, uint32_t groupidx);',
  'void SetWeaponGroup(UniverseID defensibleid, UniverseID weaponid, bool primary, uint32_t groupidx, bool value);',
  'const char* GetCurrentAmmoOfWeapon(UniverseID weaponid);',
  'bool SetAmmoOfWeapon(UniverseID weaponid, const char* newammomacro);'}) do
 pcall(ffi.cdef, line)
end

M.SUIT_GROUPS = 4                   -- primary weapon groups the ship menu offers (menu_docked.lua: 1..4)
M.SUIT_ACTION_GROUP_1 = 0x8b        -- SELECT_PRIMARY_WEAPONGROUP_1 (group n: 0x8b + n - 1)
M.SUIT_ACTION_NEXT_AMMO = 0x141     -- CYCLE_NEXT_ACTIVE_WEAPON_AMMO (the launcher's next bomb type)
M.SUIT_REPAIR_MACRO = 'spacesuit_gen_repairweapon_01_macro'
M.SUIT_LAUNCHER_MACRO = 'spacesuit_gen_bomblauncher_01_macro'
M.SUIT_AMMO = {emp = 'bomb_player_limpet_emp_01_mk1_macro', limpet = 'bomb_player_limpet_mine_01_mk1_macro'}
M.SUIT_BOMB_ITEMS = 6               -- bombs of a kind the give cheat hands over for a bomb job
-- The items a job's suit needs (ware, amount): the repair laser (most starts have it), the bomb launcher and its bombs,
-- the object scanner a hardened module wants (GM_Scan's find of a secrecy-3 module).
M.SUIT_ITEMS = {
 repair = {{'weapon_gen_spacesuit_repairlaser_01_mk1', 1}},
 emp = {{'weapon_gen_spacesuit_demolition_01_mk1', 1}, {'bomb_player_limpet_emp_01_mk1', M.SUIT_BOMB_ITEMS}},
 limpet = {{'weapon_gen_spacesuit_demolition_01_mk1', 1}, {'bomb_player_limpet_mine_01_mk1', M.SUIT_BOMB_ITEMS}},
 look = {{'software_scannerobjectmk3', 1}}}

local function text_of(value)
 if type(value) == 'string' then
  return value
 end
 if value == nil then
  return ''
 end
 return ffi.string(value)
end

local function holds(list, wanted)
 for _, value in ipairs(list) do
  if value == wanted then
   return true
  end
 end
 return false
end

-- A weapon's primary groups (sorted numbers), as the ship menu reads them.
function M.suit_weapon_groups(C, suit, weapon)
 local count = tonumber(C.GetNumWeaponGroupsByWeapon(suit, weapon)) or 0
 local groups = {}
 if count <= 0 then
  return groups
 end
 local buffer = ffi.new('UIWeaponGroup[?]', count)
 count = tonumber(C.GetWeaponGroupsByWeapon(buffer, count, suit, weapon)) or 0
 for i = 0, count - 1 do
  if buffer[i].primary then
   groups[#groups + 1] = tonumber(buffer[i].idx)
  end
 end
 table.sort(groups)
 return groups
end

-- The suit's weapons, as the ship menu lists them: {id (UniverseID), macro, launcher (a bomb launcher), groups}.
function M.suit_weapons(ctx, suit)
 local C = ctx.C
 local weapons = {}
 local slots = tonumber(C.GetNumUpgradeSlots(suit, '', 'weapon')) or 0
 for slot = 1, slots do
  local weapon = C.GetUpgradeSlotCurrentComponent(suit, 'weapon', slot)
  if tonumber(weapon) ~= 0 then
   local ok, macro = pcall(ctx.env.GetComponentData, ctx.lua_id(weapon), 'macro')
   local launcher = C.IsComponentClass(weapon, 'bomblauncher') and true or false
   weapons[#weapons + 1] = {id = weapon, macro = ok and tostring(macro) or '?', launcher = launcher,
    groups = M.suit_weapon_groups(C, suit, weapon)}
  end
 end
 return weapons
end

-- How many of the weapons are in a primary group.
local function members(weapons, group)
 local count = 0
 for _, weapon in ipairs(weapons) do
  if holds(weapon.groups, group) then
   count = count + 1
  end
 end
 return count
end

-- A primary group that holds the weapon and nothing else (so that firing it fires that tool alone: a hand laser in the
-- repair laser's group would shoot the satellite it repairs): one of its own groups, else a free group it is put into,
-- else its first group with the other weapons taken out (the ship menu's checkboxes). Returns the group and how.
function M.suit_group_for(ctx, suit, weapons, weapon)
 local C = ctx.C
 for _, group in ipairs(weapon.groups) do
  if members(weapons, group) == 1 then
   return group, 'own'
  end
 end
 for group = 1, M.SUIT_GROUPS do
  if members(weapons, group) == 0 then
   C.SetWeaponGroup(suit, weapon.id, true, group, true)
   return group, 'grouped'
  end
 end
 local group = weapon.groups[1] or 1
 for _, other in ipairs(weapons) do
  if other ~= weapon and holds(other.groups, group) then
   C.SetWeaponGroup(suit, other.id, true, group, false)
  end
 end
 if not holds(weapon.groups, group) then
  C.SetWeaponGroup(suit, weapon.id, true, group, true)
 end
 return group, 'cleared'
end

-- The suit's weapon of a macro (or, for the launcher, of the bomb launcher class) made the active primary group: by the
-- ship menu's call, or with by_key by the group's key. Returns the weapon (nil: the suit has none) and the row words.
function M.suit_select(ctx, suit, wanted_macro, by_key)
 local weapons = M.suit_weapons(ctx, suit)
 local chosen
 for _, weapon in ipairs(weapons) do
  local launcher_wanted = wanted_macro == M.SUIT_LAUNCHER_MACRO and weapon.launcher
  if weapon.macro == wanted_macro or launcher_wanted then
   chosen = weapon
   break
  end
 end
 if not chosen then
  return nil, 'no_weapon weapons=' .. #weapons
 end
 local group, how = M.suit_group_for(ctx, suit, weapons, chosen)
 local active = tonumber(ctx.C.GetDefensibleActiveWeaponGroup(suit, true))
 local words = 'group=' .. group .. ' ' .. how
 if active == group then
  return chosen, words .. ' active'
 end
 if by_key then
  ctx.tools.gate.pilot_stock_inject('action', M.SUIT_ACTION_GROUP_1 + group - 1, 0)
  return chosen, words .. ' key'
 end
 ctx.C.SetDefensibleActiveWeaponGroup(suit, true, group)
 return chosen, words .. ' menu'
end

-- The launcher's bombs: the ship menu's ammunition choice, or with by_key the next-ammunition key. Returns row words.
function M.suit_ammo(ctx, launcher, ammo, by_key)
 local ok, current = pcall(ctx.C.GetCurrentAmmoOfWeapon, launcher.id)
 current = ok and text_of(current) or '?'
 if current == ammo then
  return 'ammo=' .. ammo
 end
 if by_key then
  ctx.tools.gate.pilot_stock_inject('action', M.SUIT_ACTION_NEXT_AMMO, 0)
  return 'ammo_key from=' .. current
 end
 ctx.C.SetAmmoOfWeapon(launcher.id, ammo)
 return 'ammo_set ' .. ammo
end

-- The items a job needs, once each per bot (the BotGive cheat into this player's inventory). Returns row words or nil.
function M.suit_give(ctx, items_kind)
 local state = ctx.state
 state.suit_given = state.suit_given or {}
 local parts = {}
 -- the cue reads the ship even for items (as the bot's own give passes it): a missing key would be an MD error row
 local ship = ctx.lua_id(ctx.own_ship())
 for _, item in ipairs(M.SUIT_ITEMS[items_kind] or {}) do
  local ware = item[1]
  local amount = item[2]
  if not state.suit_given[ware] then
   state.suit_given[ware] = true
   ctx.cheat('BotGive', {ship = ship, ware = ware, amount = amount, inventory = true})
   parts[#parts + 1] = 'give ' .. ware .. '=' .. amount
  end
 end
 if #parts == 0 then
  return nil
 end
 return table.concat(parts, ' ')
end
