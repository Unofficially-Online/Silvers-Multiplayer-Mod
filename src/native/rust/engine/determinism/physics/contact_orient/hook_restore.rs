//! At the stop: each place we patched and still hold gets X4's five bytes back (C: corient_restore).
use x4::image::address;

use super::c_api;
use super::site_verify::state_of;
use super::state::STATE;
use super::types::{PATCH_BYTES, SITES};

/// X4's bytes back where our jumps stand; installed ends when every place is back.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    for i in 0..SITES {
        if STATE.done.get() >> i & 1 == 0 || state_of(i) != 1 {
            continue;
        }
        let site = STATE.sites.get()[i];
        let now = address(site.rva).load_plain::<[u8; PATCH_BYTES]>();
        if c_api::swap_bytes(site.rva, &now, &site.orig) {
            STATE.done.set(STATE.done.get() & !(1 << i));
        }
    }
    if STATE.done.get() == 0 {
        STATE.installed.set(false);
        STATE.restored.set(true);
    }
}
