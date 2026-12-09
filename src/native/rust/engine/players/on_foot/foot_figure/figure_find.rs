//! The own figure as a live U::NPC, and the cell the picks' stubs read, refreshed before X4's picks.
use x4::data::{component, npc};
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;

/// This client's own figure as a live U::NPC with that ID, else null (ffig_own_component).
pub fn own_component() -> Address {
    // C's InterlockedCompareExchange64(&ffig_own_id, 0, 0): a full-barrier read.
    let id = STATE.own_id.load(Ordering::SeqCst) as u64;
    if id == 0 {
        return Address::NULL;
    }
    let figure = match STATE.lookup.get() {
        Some(lookup) => lookup(id),
        None => c_api::registry_live(id),
    };
    let vtable = image::address(npc::global::VTABLE.rva).value() as u64;
    let alive = !figure.is_null()
        && c_api::sample_u64(figure.offset(component::VTABLE.offset)) == Some(vtable)
        && c_api::sample_u64(figure.offset(component::RUNTIME_ID.offset)) == Some(id);
    if alive { figure } else { Address::NULL }
}

/// Before X4's picks, on the frame thread that runs them: the cell the stubs read (ffig_pick_refresh).
pub fn pick_refresh() {
    if !STATE.picks_installed.is_set() {
        return;
    }
    STATE.pick_cell.set(own_component());
    STATE.pick_refreshes.fetch_add(1, Ordering::SeqCst);
}
