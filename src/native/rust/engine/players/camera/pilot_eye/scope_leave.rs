//! Scope exit (pilot_present's pres_leave, before the identity goes back): every pointer back, the last swapped
//! first; one the engine replaced in the scope stays the engine's (counted lost).
use x4::{Address, Ordering};

use super::anchor_rest;
use super::c_api;
use super::state::STATE;

/// The anchor scene, the other bank, this bank, then the controller's vtable (peye_leave).
pub fn leave() {
    anchor_rest::leave();
    if STATE.main_published.is_set() {
        let at = STATE.main_at.get();
        if at.load_plain::<Address>() == c_api::block_address(STATE.main_bank.get()) {
            at.store_plain(STATE.main_saved.get());
        } else {
            STATE.lost.fetch_add(1, Ordering::SeqCst);
        }
        STATE.main_published.set(false);
    }
    if STATE.published.is_set() {
        let at = STATE.block_at.get();
        if at.load_plain::<Address>() == c_api::block_address(STATE.bank.get()) {
            at.store_plain(STATE.block_saved.get());
        } else {
            STATE.lost.fetch_add(1, Ordering::SeqCst);
        }
        STATE.published.set(false);
    }
    if STATE.live.is_set() {
        STATE.live.set(false);
        let copy = c_api::vt_copy();
        let before = STATE.ctl.get().compare_exchange_u64(copy.value() as u64, c_api::stock().value() as u64);
        if before != copy.value() as u64 {
            STATE.lost.fetch_add(1, Ordering::SeqCst);
        }
    }
}
