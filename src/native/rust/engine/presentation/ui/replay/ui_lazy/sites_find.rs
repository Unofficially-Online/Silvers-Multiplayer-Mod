//! X4's own display code that asks like the UI: the open map's draw routine asks for the storage of the stations
//! it shows with no Lua on the stack. A call with one of these return addresses in its chain is a UI query
//! (ul_from_display; the sites stay C data in ui_lazy/c_shared_sites.h, tests change them).
use super::c_api;
use super::types::CHAIN;

/// 1 when one of the display sites is in `chain` (C's loops in order).
pub fn is_display_site(chain: &[u32; CHAIN]) -> bool {
    for link in chain {
        for s in 0..c_api::display_site_count() {
            if *link == c_api::display_site(s) {
                return true;
            }
        }
    }
    false
}
