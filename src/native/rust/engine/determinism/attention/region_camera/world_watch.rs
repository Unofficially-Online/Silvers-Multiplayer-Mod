//! The world going or gone (C's rc_world_gone, rc_teardown_watch, rc_standin): X4's teardown under way (mass
//! traffic's MT_TEARDOWN), or g_Universe no longer the universe the stand-ins were latched in. From the first sight
//! until the next install no stand-in answers: every stub asks X4, and the shadow universes hold X4's own player and
//! camera again (rc_standins_off). Asked by the main thread's frame wait, every stub read and every frame look; the
//! first thread that sees it (a pass thread inside a stub too) turns the stand-ins off.
use x4::data::universe;
use x4::{Address, Ordering, image};

use super::c_api::{installed, page, world_going};
use super::checks::patches_restore::standins_off;
use super::state::STATE;

/// g_Universe now, NULL without the image (tests without X4).
pub fn universe_now() -> Address {
    if image::base().is_null() {
        return Address::NULL;
    }
    image::load_global(&universe::global::INSTANCE)
}

/// True once the world went (the first sight turns the stand-ins off and counts it).
pub fn world_gone() -> bool {
    if STATE.gone.load(Ordering::SeqCst) != 0 {
        return true;
    }
    if installed() == 0 {
        return false;
    }
    let latched = STATE.universe.get();
    let now = universe_now();
    if world_going() == 0 && (latched.is_null() || now == latched) {
        return false;
    }
    if STATE.gone.swap(1, Ordering::SeqCst) == 0 {
        STATE.gone_offs.fetch_add(1, Ordering::SeqCst);
        standins_off();
    }
    true
}

/// The main thread's frame wait (render_midstep's rmid_wait): a teardown seen while it runs.
pub fn teardown_watch() {
    if installed() != 0 && !page().is_null() {
        world_gone();
    }
}

/// A stand-in camera as the stubs read it from its page slot: NULL once the world went (counted) or without a page.
pub fn standin(slot: Address) -> Address {
    if page().is_null() {
        return Address::NULL;
    }
    if world_gone() {
        STATE.gone_asks.fetch_add(1, Ordering::SeqCst);
        return Address::NULL;
    }
    Address::new(slot.load_plain::<usize>())
}
