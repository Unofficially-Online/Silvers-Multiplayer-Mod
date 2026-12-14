//! The walking update: X4's re-pointed per-frame call updates its own player's first-person controller, then every
//! walking slot's in its scope.
use x4::Address;
use x4::guard::{self, Filter};

use super::c_api;
use super::fail_async_with;
use super::state::{STATE, bump, slot};
use super::types::{FIRST_SLOT, LAST_SLOT};

/// Every walking slot's controller updated in its scope, after X4's own player's (pfslot_update_walkers).
pub fn update_walkers() {
    for k in FIRST_SLOT..=LAST_SLOT {
        let walk = slot(k);
        if walk.walking.get() == 0 {
            continue;
        }
        // Its ship died earlier in this frame: its room, the walk's frame, is being killed.
        if c_api::slot_ship_dying(k) != 0 {
            bump(&STATE.dying_skips);
            continue;
        }
        if c_api::slot_enter(k) == 0 {
            fail_async_with(c"slot_update_scope");
            return;
        }
        let faulted = guard::catch(Filter::AccessViolation, || {
            c_api::rescene(walk.fpc.get());
            c_api::update(walk.fpc.get());
        })
        .is_err();
        let left = c_api::slot_leave(k);
        bump(&walk.updates);
        if faulted {
            fail_async_with(c"slot_update_fault");
            return;
        }
        if left == 0 {
            fail_async_with(c"slot_update_leave");
            return;
        }
    }
}

/// The re-pointed call in X4's frame update (X4 calls it, frame thread): X4's update of the singleton's FPC, then
/// every walking slot's (pfslot_update).
pub fn update(fpc: Address) {
    if c_api::frame_thread() != 0 && c_api::scope_slot() == 0 {
        c_api::rescene(fpc); // X4's own FPC: its character in its zone's scene
    }
    c_api::update(fpc);
    bump(&STATE.hook_calls);
    if c_api::frame_thread() == 0 || c_api::scope_slot() != 0 {
        fail_async_with(c"slot_update_outside_frame");
        return;
    }
    STATE.update_tick.set(c_api::issued());
    update_walkers();
}
