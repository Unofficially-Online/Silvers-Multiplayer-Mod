//! The owner question of a production module's update: a module of a slot's own faction is answered "the player
//! faction's" and its slot becomes the pending one. SIMULATION-AFFECTING: X4's update branches on the answer.
use x4::{Address, Ordering};

use super::c_api;
use super::kinds_resolve::kind_of;
use super::state::STATE;
use super::types::{KIND_OWN, LAST_SLOT};

/// The answer for `owner` (the module's) when `now` is X4's player faction as it stands (rsch_finish_owner).
pub fn finish_owner(owner: Address, now: Address) -> Address {
    STATE.pending.set(0);
    STATE.finishes.fetch_add(1, Ordering::SeqCst);
    if !STATE.armed.is_set() || owner.is_null() {
        return owner;
    }
    if x4::os::thread_id() != c_api::ui_thread() {
        if owner != now {
            STATE.offthread.fetch_add(1, Ordering::SeqCst);
        }
        return owner;
    }
    for k in 2..=LAST_SLOT {
        if !c_api::player(k).is_null() && c_api::faction(k) == owner && kind_of(k) == KIND_OWN {
            STATE.pending.set(k);
            return now;
        }
    }
    owner
}

/// The owner questions' call: the module's owner through its vtable, then the answer (rsch_owner_hook).
pub fn owner_hook(module: Address) -> Address {
    let owner = c_api::module_owner(module);
    finish_owner(owner, c_api::player_faction())
}
