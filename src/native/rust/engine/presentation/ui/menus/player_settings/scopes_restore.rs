//! The swap's end on the UI thread: every byte of X4's player back, a committed apply's values into the slot's
//! table, a UI scope's changes refused and counted.
use x4::Address;

use super::c_api;
use super::state::{STATE, bump};
use super::types::{KIND_APPLY, REGION_WARES, REGIONS};
use super::world_read::load_pointer;

/// Close the innermost scope: true left as entered; false when it was another kind or the cover changed inside.
/// Everything is put back (pss_swap_close).
pub fn close(kind: u32, commit: bool) -> bool {
    let swap = &STATE.swap;
    if swap.depth.get() == 0 {
        return false;
    }
    let player = swap.player.get();
    let mut ok = u32::from(swap.kind.at(swap.depth.get() as usize - 1)) == kind;
    swap.depth.set(swap.depth.get() - 1);
    let depth = swap.depth.get() as usize;
    if swap.covered.at(depth) != 0 {
        let cover_at = player.offset(x4::data::entity::COVER);
        if load_pointer(cover_at) != swap.cover_faction.get() {
            ok = false;
        }
        cover_at.store_plain(swap.saved_cover.get());
        swap.cover_on.set(0);
        swap.saved_cover.set(Address::new(0));
        swap.cover_faction.set(Address::new(0));
    }
    if depth == 0 {
        let values = c_api::slot_values(swap.slot.get() as usize);
        for r in 0..REGIONS {
            let region = c_api::region(r);
            let (field, mine) = (player.offset(region.offset), values.offset(region.at));
            // The ware vector always: X4 may have moved its heap block, and the table owns it now.
            if kind == KIND_APPLY && ((ok && commit) || r == REGION_WARES) {
                c_api::copy(mine, field, region.size);
            } else if kind == KIND_APPLY {
                // a fault or a changed cover: the session stops, the table stays
            } else if !c_api::same(mine, field, region.size) {
                bump(&STATE.counters.refused);
                STATE.refused_region.set(c_api::region_name(r));
            }
            c_api::copy(field, c_api::saved_at(region.at), region.size);
        }
        swap.slot.set(0);
        swap.player.set(Address::new(0));
    }
    ok
}

/// Every scope closed at once (a pass that finds a scope open, a stop) (pss_swap_unwind).
pub fn unwind_all() {
    let swap = &STATE.swap;
    while swap.depth.get() != 0 {
        close(u32::from(swap.kind.at(swap.depth.get() as usize - 1)), false);
    }
    swap.present_on.set(0);
}
