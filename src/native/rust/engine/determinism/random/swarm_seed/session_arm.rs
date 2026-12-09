//! The pin, the arming and the stop (C's swseed_site, swseed_pin, swseed_arm, swseed_restore).
use x4::data::randomized_formation_shape;
use x4::{CText, image, mem};

use super::c_api;
use super::state::STATE;
use super::types::{FUNCTION_BYTES, ORIGINAL, PATCHED, SITE_IN_FUNCTION};

/// The byte at the site now (a guarded read; 0 when unreadable).
pub fn site_read() -> u8 {
    let site = randomized_formation_shape::proposed::site::SEED_IMUL_E9D689.rva;
    image::address(site).read::<u8>().unwrap_or(0)
}

/// The pinned function, whichever of the two prefixes the site holds now.
pub fn pin_verify() -> bool {
    let pin = &randomized_formation_shape::proposed::pin::MEMBER_OFFSET_WHOLE;
    let mut copy = [0u8; FUNCTION_BYTES];
    if image::base().is_null() || !pin.entry().read_into(&mut copy) {
        return false;
    }
    let site = &mut copy[SITE_IN_FUNCTION];
    if *site != ORIGINAL && *site != PATCHED {
        return false;
    }
    *site = ORIGINAL;
    mem::hash_ok(&copy, pin.sha())
}

/// gate.swarm_seed(1): true when the site holds our prefix (now or already).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return site_read() == PATCHED;
    }
    if image::base().is_null() {
        STATE.why.set(CText::of(c"no_image"));
        return false;
    }
    if !pin_verify() {
        STATE.why.set(CText::of(c"pin"));
        return false;
    }
    if site_read() != ORIGINAL {
        STATE.why.set(CText::of(c"site"));
        return false;
    }
    if !c_api::swap(ORIGINAL, PATCHED) {
        STATE.why.set(CText::of(c"swap"));
        return false;
    }
    STATE.installed.set(1);
    STATE.why.set(CText::of(c"-"));
    true
}

/// The stop: X4's byte back (a foreign value stays).
pub fn restore() {
    if STATE.installed.get() != 0 && c_api::swap(PATCHED, ORIGINAL) {
        STATE.installed.set(0);
    }
}
