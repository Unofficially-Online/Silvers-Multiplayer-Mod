//! The HUD's place in the pass: X4 moved the UI anchor back for slot 1's player, so it is connected to this
//! client's slot again in a scope (pres_anchor_check). The caller is outside any scope.
use core::sync::atomic::Ordering::SeqCst;

use x4::guard::{self, Filter};
use x4::{Address, data, image};

use super::state::STATE;
use super::{c_api, fault_filter, rng_latch, rng_restore};

/// Connects the anchor again when the HUD moves and it is not where the scope shows it; false after a fault in
/// X4's connect (its text and detail written by the filter).
pub fn anchor_check() -> bool {
    let universe_at = image::address_in(c_api::native_base(), data::universe::global::INSTANCE.rva);
    if STATE.lifecycle.hud.get() == 0 {
        return true;
    }
    let Some(universe) = universe_at.read::<Address>().filter(|u| !u.is_null()) else { return true };
    if c_api::anchor_placed(universe, STATE.lifecycle.slot.get()) != 0 {
        return true;
    }
    if !c_api::scope_enter() {
        return true; // the next pass
    }
    let (word, rng) = rng_latch::latch();
    let fault = guard::catch(Filter::Custom(fault_filter::anchors), || {
        // Never NULL while presenting: the arming refuses a client k without all of X4's functions.
        c_api::call_object(STATE.functions.get().anchors.expect("pres_fn.anchors"), universe);
        STATE.counts.anchor_moves.fetch_add(1, SeqCst);
        STATE.lifecycle.anchor_moved.set(1);
    })
    .is_err();
    if fault {
        STATE.counts.faults.fetch_add(1, SeqCst);
    }
    rng_restore::restore(rng, word);
    c_api::scope_leave();
    !fault
}
