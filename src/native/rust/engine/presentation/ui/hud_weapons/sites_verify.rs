//! The tick check: every site still calls our trampoline (core/gate.c stops the gate with HUDW_STOP_REASON).
use x4::{CText, image};

use super::c_api;
use super::state::STATE;
use super::types::SITES;

/// 1 when not installed or every site holds our call; else "site_lost" the first time (C: hudw_check).
pub fn verify() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    for site in 0..SITES {
        let mut now = [0u8; 5];
        if !image::address(c_api::site_rva(site as u32)).read_into(&mut now)
            || now != STATE.patched.get()[site]
        {
            if STATE.check_why.get().is(c"-") {
                STATE.check_why.set(CText::of(c"site_lost"));
            }
            return false;
        }
    }
    true
}
