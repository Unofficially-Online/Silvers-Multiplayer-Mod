//! The UI's Lua event raise as X4 calls it: an undock, undocked or stand-up event (known by the raise's return
//! address) goes to this client's UI only when it is the event of the slot whose scope is open (none: slot 1);
//! else it is held and counted. Every other event goes on to X4's raise.
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{SITE_GETUP, SITE_OTHER, SITE_UNDOCK, SITE_UNDOCKED};

/// Which of the sites a raise's return address `from` is, with the image at `base` (udscr_site).
pub fn site(from: usize, base: Address) -> u32 {
    let at = |rva: u32| image::address_in(base, rva).value();
    if from == at(c_api::undock_return()) {
        SITE_UNDOCK
    } else if from == at(c_api::undocked_return()) {
        SITE_UNDOCKED
    } else if from == at(c_api::getup_return()) {
        SITE_GETUP
    } else {
        SITE_OTHER
    }
}

/// The event goes to this client's UI: any other event, or the event of the slot whose scope is open (none:
/// slot 1) on that slot's client (udscr_pass).
pub fn pass(site: u32, scope_slot: u32, own_slot: u32) -> bool {
    site == SITE_OTHER || (if scope_slot != 0 { scope_slot } else { 1 }) == own_slot
}

/// The slot whose scope is open now: the tests' stand-in or pilot_stock's scope slot.
pub fn scope_slot() -> u32 {
    match STATE.scope_test.get() {
        Some(scope) => scope(),
        None => c_api::stock_scope_slot(),
    }
}

/// The raise of `events` and `name` from return address `from` (udscr_raise_impl): held (0) or X4's raise
/// through `original`.
pub fn raise(original: c_api::Raise, from: usize, events: Address, name: Address) -> u64 {
    let site = site(from, c_api::image_base());
    if site != SITE_OTHER {
        if !pass(site, scope_slot(), c_api::own_slot()) {
            STATE.held[site as usize].fetch_add(1, Ordering::SeqCst);
            return 0;
        }
        STATE.shown[site as usize].fetch_add(1, Ordering::SeqCst);
    }
    c_api::call_raise(original, events, name)
}
