//! The runtime IDs an open effect call takes, by route (runtime_ids' assign observer).
use x4::gate;

use super::c_api::route_shared;
use super::state::STATE;

/// One runtime ID assigned: counted for the open effect call on the simulation thread, the first shared one
/// kept (C's prng_assign_seen).
pub fn assign_count(route: u32, id: u64) {
    let ids = &STATE.effect_ids;
    if ids.depth.get() == 0 || !gate::on_frame_thread() {
        return;
    }
    if route == route_shared() {
        let shared = ids.shared.get();
        ids.shared.set(shared.wrapping_add(1));
        if shared == 0 {
            ids.first.set(id);
        }
        STATE.ids_shared.set(STATE.ids_shared.get().wrapping_add(1));
    } else {
        ids.local.set(ids.local.get().wrapping_add(1));
        STATE.ids_local.set(STATE.ids_local.get().wrapping_add(1));
    }
}
