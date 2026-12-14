//! The navigation code the schema-2 census reads is the code it was written for (C: world_nav_layout_pins).
use super::c_api::{live_prefixes, unpatched_hash};
use super::state::STATE;
use super::types::NAV_PINS;

/// Whether the resident navigation prefixes are original or exact thunks and every pinned code hashes right.
pub fn pins_verify() -> bool {
    if !live_prefixes() {
        return false;
    }
    for i in 0..NAV_PINS {
        let pin = STATE.nav.pins.at(i);
        if !unpatched_hash(pin.rva, pin.length, pin.sha) {
            return false;
        }
    }
    true
}
