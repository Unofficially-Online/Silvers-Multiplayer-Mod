//! New root instances follow their slot: X4's two calls that make root instances go through the constructor's
//! hook. A frame's cue is the static cue while it makes an instance, so the frame rule never sees the instance
//! being made: the constructor does.
use x4::Address;
use x4::data::cue;

use super::c_api;
use super::claims_set;
use super::owners_find::{owner_of, slot_of};
use super::state::{STATE, count};
use super::types::SLOTS_U32;

/// MD::Cue_CreateInstance's prototype (this, the static cue, the parent instance) -> the instance.
pub type CreateFn = extern "C" fn(Address, Address, Address) -> Address;

/// A root instance was made: while slot k's own work runs in its scope (its offers' generation, or a frame of a
/// cue it owns further up the MD stack), the new instance is slot k's (mpp_created_root).
pub fn created_root(made: Address) {
    let scope = c_api::scope_slot();
    if c_api::armed() == 0 || made.is_null() || !x4::gate::on_frame_thread() {
        return;
    }
    // Slot 1's own work: a frame of a cue slot 1 owns, outside every scope.
    let k = if scope != 0 {
        scope
    } else if (STATE.notices_on.get() != 0 || STATE.gen1_depth.get() != 0) && STATE.depth1.get() != 0 {
        1
    } else {
        0
    };
    if !(1..=SLOTS_U32).contains(&k) || (k >= 2 && !(STATE.generating.get() == k || STATE.depth.get() != 0)) {
        return;
    }
    count(&STATE.counts.created);
    if slot_of(made) == k {
        return; // already slot k's through its parents (an instantiating sub-cue of an owned tree)
    }
    let Some(id) = made.offset(cue::ID).read::<u64>() else {
        return;
    };
    if id != 0 && owner_of(id) == 0 && claims_set::claim_id(k, id) {
        count(&STATE.counts.generated);
        if STATE.notice_depth.get() != 0 && STATE.notice_open.get() == k {
            count(&STATE.counts.notice_claims);
        }
        if k == 1 && STATE.gen1_depth.get() != 0 {
            count(&STATE.counts.gen1_claims);
        }
    }
}

/// The constructor's hook: X4's constructor, then a root instance (no parent) is checked for its slot
/// (mpp_create_hook).
pub extern "C" fn create_hook(this: Address, model: Address, parent: Address) -> Address {
    let made = cue::function::CREATE_INSTANCE.as_c_fn::<CreateFn>()(this, model, parent);
    if parent.is_null() {
        created_root(made);
    }
    made
}
