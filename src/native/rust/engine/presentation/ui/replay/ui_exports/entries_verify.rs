//! The gate tick's check (ux_check): every redirected entry still holds our stub's RVA; else stop 195 (stage
//! entry_changed).
use super::c_api;
use super::state::{STATE, set_stage};

/// True while every redirected entry holds our stub (or nothing is installed).
pub fn verify_entries() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    for i in 0..STATE.count.get() {
        if c_api::entry_of(i).load_plain::<u32>() != c_api::stub_rva(i, c_api::image_base()) {
            set_stage(c"entry_changed");
            return false;
        }
    }
    true
}
