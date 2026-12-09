//! The world, read only: X4's player, the true player faction, a faction's slot, a slot's bytes live or
//! canonical, the ware vectors, std::string texts, theme IDs and logos.
use x4::{Address, data};

use super::c_api;
use super::state::STATE;
use super::types::{PLAYER_SLOTS, REGIONS, Region};

/// X4's player object, or None (pnat_player).
pub fn player() -> Option<Address> {
    let player = c_api::player();
    (!player.is_null()).then_some(player)
}

/// The pointer stored at `at` (C's memcpy of 8 bytes).
pub fn load_pointer(at: Address) -> Address {
    at.load_plain::<Address>()
}

/// X4's player faction as the simulation knows it, also while a faction scope or the view has swapped
/// g_PlayerFaction (pss_true_player_faction).
pub fn true_player_faction() -> Address {
    if c_api::faction_presentation_open() != 0 {
        return c_api::faction_presentation_canonical(); // the presentation holds the slot's own faction in its place
    }
    if c_api::faction_simulation_slot() != 0 {
        return c_api::faction_simulation_saved(); // and so does the update of a container of a slot's own faction
    }
    if c_api::trade_scope_open() != 0 {
        return c_api::trade_scope_saved();
    }
    if c_api::faction_view_open() != 0 {
        return c_api::faction_view_saved();
    }
    c_api::player_faction()
}

/// `faction` is X4's player faction for a reader: g_PlayerFaction, or while a scope holds a slot's values, the
/// true player faction (pss_is_player).
pub fn is_player(faction: Address) -> bool {
    faction == c_api::player_faction() || (STATE.swap.slot.get() != 0 && faction == true_player_faction())
}

/// Slot k (2..N) whose table answers for `faction`, or 0 (pss_slot_of).
pub fn slot_of(faction: Address) -> usize {
    if faction.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS)
        .find(|&k| {
            let slot = &STATE.slots[k];
            slot.used.get() != 0 && slot.faction.get().value() == faction.value()
        })
        .unwrap_or(0)
}

/// The region whose block bytes hold `at`, None outside every region.
fn region_holding(at: usize) -> Option<Region> {
    (0..REGIONS).map(c_api::region).find(|region| region.holds(at))
}

/// Slot k's bytes at block offset `at` as they are now: the canonical player's field while slot k's scope holds
/// it, else its table (pss_live).
pub fn live(k: usize, at: usize) -> Address {
    let player = STATE.swap.player.get();
    if STATE.swap.slot.get() as usize == k
        && !player.is_null()
        && let Some(region) = region_holding(at)
    {
        return player.offset(region.offset + (at - region.at));
    }
    c_api::slot_values(k).offset(at)
}

/// X4's player's own bytes at block offset `at` (saved while a scope holds slot k's), None without a player
/// (pss_canonical).
pub fn canonical(at: usize) -> Option<Address> {
    if STATE.swap.slot.get() != 0 && !STATE.swap.player.get().is_null() {
        return Some(c_api::saved_at(at));
    }
    let player = player()?;
    region_holding(at).map(|region| player.offset(region.offset + (at - region.at)))
}

/// A vector of pointers with `inline_capacity` inline holds `value`; its data at +0 or inline, its capacity at
/// `capacity_at`, its size at `size_at` (pss_vec_has).
pub fn vector_holds(
    vector: Address,
    inline_capacity: u64,
    capacity_at: usize,
    size_at: usize,
    value: Address,
) -> bool {
    let capacity = vector.offset(capacity_at).load_plain::<u64>();
    let size = vector.offset(size_at).load_plain::<u64>();
    let data = if capacity == inline_capacity { vector } else { load_pointer(vector) };
    let mut i = 0u64;
    while i < size && !data.is_null() {
        if load_pointer(data.offset(8 * i as usize)) == value {
            return true;
        }
        i += 1;
    }
    false
}

/// The player's illegal wares vector at `vector` holds `ware` (X4's small vector: 4 inline).
pub fn wares_hold(vector: Address, ware: Address) -> bool {
    vector_holds(
        vector,
        u64::from(data::small_vector::proposed::INLINE_CAPACITY),
        data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_CAPACITY,
        data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_SIZE,
        ware,
    )
}

/// The illegal wares vector's size (pss_vec_size).
pub fn vector_size(vector: Address) -> u64 {
    vector.offset(data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_SIZE).load_plain::<u64>()
}

/// A std::string at `s` into `out` (MSVC: 16 inline, size and capacity after): its length, up to the room less one;
/// 0 when unreadable (pss_string). The text ends at its first NUL, as C's string does.
pub fn string_read(s: Address, out: &mut [u8]) -> usize {
    if s.is_null() {
        return 0;
    }
    let Some(size) = s.offset(data::std_string::SIZE).read::<u64>() else {
        return 0;
    };
    let Some(capacity) = s.offset(data::std_string::CAPACITY).read::<u64>() else {
        return 0;
    };
    let mut text = s;
    if capacity >= u64::from(data::std_string::proposed::INLINE_CAPACITY_10) {
        match s.read::<Address>() {
            Some(pointer) => text = pointer,
            None => return 0,
        }
    }
    let room = out.len() - 1;
    let n = if size < room as u64 { size as usize } else { room };
    if n != 0 && (text.is_null() || !text.read_into(&mut out[..n])) {
        return 0;
    }
    out[..n].iter().position(|&byte| byte == 0).unwrap_or(n)
}

/// FNV-1a 32 of a text: the receipt's short form of an ID (pss_fnv32).
pub fn fnv32(text: &[u8]) -> u32 {
    text.iter().fold(0x811c_9dc5u32, |hash, &byte| (hash ^ u32::from(byte)).wrapping_mul(0x0100_0193))
}

/// A theme's ID into `out`: its length, 0 none (pss_theme_id).
pub fn theme_id(theme: Address, out: &mut [u8]) -> usize {
    if theme.is_null() {
        return 0;
    }
    string_read(theme.offset(data::theme::proposed::ID), out)
}

/// A faction's logo file into `out` (its length, 0 none or unreadable) and whether it is personal (pss_logo).
pub fn logo(faction: Address, out: &mut [u8]) -> (usize, bool) {
    if faction.is_null() {
        return (0, false);
    }
    let Some(faction_data) = faction.offset(data::faction::proposed::DATA).read::<Address>() else {
        return (0, false);
    };
    if faction_data.is_null() {
        return (0, false);
    }
    let length = string_read(faction_data.offset(data::faction_data::proposed::LOGO_FILE), out);
    let personal = faction_data
        .offset(data::faction_data::proposed::LOGO_PERSONAL)
        .read::<u8>()
        .is_some_and(|flag| flag != 0);
    (length, personal)
}

/// The pointer word at block offset `at` of a copied block.
pub fn word_at(block: &[u8], at: usize) -> Address {
    let mut bytes = [0u8; 8];
    bytes.copy_from_slice(&block[at..at + 8]);
    Address::new(u64::from_le_bytes(bytes) as usize)
}

/// The u64 at block offset `at` of a copied block.
pub fn u64_at(block: &[u8], at: usize) -> u64 {
    let mut bytes = [0u8; 8];
    bytes.copy_from_slice(&block[at..at + 8]);
    u64::from_le_bytes(bytes)
}

/// The u32 at block offset `at` of a copied block.
pub fn u32_at(block: &[u8], at: usize) -> u32 {
    let mut bytes = [0u8; 4];
    bytes.copy_from_slice(&block[at..at + 4]);
    u32::from_le_bytes(bytes)
}
