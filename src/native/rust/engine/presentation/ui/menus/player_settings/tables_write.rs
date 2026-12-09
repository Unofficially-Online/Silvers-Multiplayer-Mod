//! The slots' factions and tables, in the pass, the same on every client: a table filled from X4's player's own
//! fields when its faction is first known, the ware vector rebuilt through X4's own push_back.
use x4::c::Opaque;
use x4::{Address, data};

use super::c_api;
use super::state::{STATE, bump};
use super::types::{AT_WARES, BLOCK, PLAYER_SLOTS, REGION_WARES, REGIONS};
use super::world_read::{canonical, load_pointer, player, true_player_faction, vector_size};

/// Slot k's table from X4's player's own fields (the saved bytes while a scope holds a slot's): the regions as
/// they are, the ware vector rebuilt through X4's push_back, the rest of the block zero (pss_fill).
pub fn fill(k: usize) -> bool {
    if player().is_none() {
        return false;
    }
    let values = c_api::slot_values(k);
    c_api::zero(values, BLOCK);
    for r in 0..REGIONS {
        if r != REGION_WARES {
            let region = c_api::region(r);
            c_api::copy(values.offset(region.at), canonical(region.at).expect("pss_canonical"), region.size);
        }
    }
    let vector = values.offset(AT_WARES);
    // empty, inline
    vector
        .offset(data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_CAPACITY)
        .store_plain(u64::from(data::small_vector::proposed::INLINE_CAPACITY));
    let own = canonical(AT_WARES).expect("pss_canonical");
    let size = vector_size(own);
    let capacity = own.offset(data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_CAPACITY).load_plain::<u64>();
    let wares = if capacity == u64::from(data::small_vector::proposed::INLINE_CAPACITY) {
        own
    } else {
        load_pointer(own)
    };
    let mut i = 0u64;
    while i < size && !wares.is_null() {
        let ware = load_pointer(wares.offset(8 * i as usize));
        c_api::push_back(vector, ware);
        bump(&STATE.counters.fill_wares);
        i += 1;
    }
    STATE.slots[k].filled.set(1);
    bump(&STATE.counters.fills);
    true
}

/// Each slot's faction now, and its table filled when the faction is first known (pss_refresh).
pub fn refresh() {
    let player_faction = true_player_faction();
    for k in 2..=PLAYER_SLOTS {
        let slot = &STATE.slots[k];
        let faction =
            if k <= c_api::slot_count() as usize { c_api::slot_faction(k as u32) } else { Address::new(0) };
        slot.faction.set(Opaque::of_value(faction.value()));
        if !faction.is_null() && faction != player_faction && slot.filled.get() == 0 {
            fill(k);
        }
        slot.used.set(i32::from(!faction.is_null() && faction != player_faction && slot.filled.get() != 0));
    }
}
