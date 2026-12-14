//! The HUD's place back with the canonical player: the end of presenting, or the slot's ship died
//! (pres_anchor_home).
use core::sync::atomic::Ordering::SeqCst;

use x4::guard::{self, Filter};
use x4::{Address, data, image};

use super::state::STATE;
use super::{c_api, rng_latch, rng_restore};

/// Lets X4 connect the anchor for its own player when this module moved it; an access violation in X4's
/// connect is counted.
pub fn anchor_home() {
    if STATE.lifecycle.anchor_moved.get() == 0 {
        return;
    }
    let (word, rng) = rng_latch::latch();
    STATE.lifecycle.anchor_moved.set(0);
    let universe_at = image::address_in(c_api::native_base(), data::universe::global::INSTANCE.rva);
    let guarded = guard::catch(Filter::AccessViolation, || {
        if let Some(universe) = universe_at.read::<Address>().filter(|u| !u.is_null()) {
            c_api::call_object(STATE.functions.get().anchors.expect("pres_fn.anchors"), universe);
        }
    });
    if guarded.is_err() {
        STATE.counts.faults.fetch_add(1, SeqCst);
    }
    rng_restore::restore(rng, word);
}
