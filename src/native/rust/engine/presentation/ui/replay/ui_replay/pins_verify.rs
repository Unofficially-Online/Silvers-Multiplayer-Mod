//! The pins (C's uirep_pins, ui_replay/sites.h): every hooked function hashes as studied and starts with the bytes
//! its stride copies, the functions the replay calls or reads hash as studied, the soft target sites hold their
//! bytes, and the two MD actions' vtables run the functions the target sweep knows. Checked once.
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::{HOOKS, SITES};

/// The first failing pin's RVA, or None when all hold (in C's order: hooks, the pin table, the sites, the vtables).
fn first_failing() -> Option<u32> {
    for i in 0..HOOKS {
        let rva = c_api::hook_rva(i);
        let prefix = c_api::hook_prefix(i) as usize;
        if !(c_api::hook_pin_holds(i) && image::bytes_are(rva, &c_api::hook_bytes(i)[..prefix])) {
            return Some(rva);
        }
    }
    for i in 0..c_api::pin_count() {
        if !c_api::pin_holds(i) {
            return Some(c_api::pin_rva(i));
        }
    }
    for i in 0..SITES {
        let rva = c_api::site_rva(i);
        if !image::bytes_are(rva, &c_api::site_bytes(i)) {
            return Some(rva);
        }
    }
    let set_vtable = c_api::md_set_vtable();
    if c_api::md_run_entry(set_vtable) != image::address(c_api::md_set_fn()) {
        return Some(set_vtable);
    }
    let clear_vtable = c_api::md_clear_vtable();
    if c_api::md_run_entry(clear_vtable) != image::address(c_api::md_clear_fn()) {
        return Some(clear_vtable);
    }
    None
}

/// True when every pin holds; the first check decides for good (1 held, -1 failed, its RVA in pin_failed_rva).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let failing = first_failing();
        if let Some(rva) = failing {
            c_api::set_pin_failed_rva(rva);
        }
        STATE.pins_checked.set(if failing.is_none() { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
