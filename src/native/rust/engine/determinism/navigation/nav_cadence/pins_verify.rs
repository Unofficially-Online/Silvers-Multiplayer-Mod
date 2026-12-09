//! The pins of the two scheduling blocks (hashed with every site read as its original branch), the per-tick check
//! that everything is still ours, and the gate's ownership check.
use x4::CText;
use x4::data::navigation_controller;
use x4::facts::Function;
use x4::{Ordering, image, mem, os, pin_ok};

use super::c_api;
use super::sites_read::sites_are;
use super::state::{STATE, fail};
use super::types::{PIN_COPY, SITES, mode};

/// The old fixed-tick mod's DLL (C's L"x4lan_fixedtick_64.dll"), whose own patches ours must not race.
pub const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");

/// An ASCII text as UTF-16 (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// A pinned block hashed with every site inside it read as its original branch; false when unreadable, too
/// large, or a site holds a value of none of the modes (C's nav_cadence_pin_ok).
pub fn verify_block(block: &Function) -> bool {
    let size = block.size as usize;
    let mut copy = [0u8; PIN_COPY];
    if size > PIN_COPY || !image::address(block.rva).read_into(&mut copy[..size]) {
        return false;
    }
    for i in 0..SITES {
        let site = STATE.sites.at(i);
        let at = site.rva;
        if at < block.rva || at + 2 > block.rva + block.size {
            continue;
        }
        let offset = (at - block.rva) as usize;
        let value = u16::from_le_bytes([copy[offset], copy[offset + 1]]);
        if value != site.original && value != site.distant && value != site.every {
            return false;
        }
        copy[offset..offset + 2].copy_from_slice(&site.original.to_le_bytes());
    }
    mem::hash_ok(&copy[..size], block.sha())
}

/// The update's head the nav module pins, then both scheduling blocks (C's nav_cadence_pins).
pub fn verify_pins() -> bool {
    pin_ok(&navigation_controller::proposed::pin::UPDATE_HEAD)
        && verify_block(&navigation_controller::proposed::pin::UPDATE_PARAMS_SCHEDULE)
        && verify_block(&navigation_controller::proposed::pin::UPDATE_PROBE_SCHEDULE)
}

/// Both scheduling blocks still hash as pinned.
fn blocks_unchanged() -> bool {
    verify_block(&navigation_controller::proposed::pin::UPDATE_PARAMS_SCHEDULE)
        && verify_block(&navigation_controller::proposed::pin::UPDATE_PROBE_SCHEDULE)
}

/// The main thread's tick check: the sites, the blocks and the nav module's entry still ours, no failure; a
/// failure sets the stage and stops the gate with reason 95 (C's nav_cadence_check).
pub fn verify_tick() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let wanted = if STATE.patched.get() != 0 { STATE.mode.get() } else { mode::OBSERVE };
    let why = if os::module_loaded(&FIXED_TICK_DLL) {
        Some(c"foreign_module")
    } else if !sites_are(wanted) {
        Some(c"site_changed")
    } else if !blocks_unchanged() {
        Some(c"block_changed")
    } else if !c_api::nav_entry_owned() {
        Some(c"nav_module")
    } else {
        None
    };
    if let Some(why) = why {
        fail(CText::of(why));
        return false;
    }
    true
}

/// The patched sites hold our branches (C's nav_cadence_owned).
pub fn owned() -> bool {
    STATE.patched.get() == 0 || sites_are(STATE.mode.get())
}
