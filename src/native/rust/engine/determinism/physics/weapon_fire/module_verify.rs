//! The entries' ownership and the gate tick's check, stop 132 on a failure (C's wfire_owned, wfire_check).
use core::ffi::CStr;
use core::sync::atomic::Ordering;

use x4::{Address, CText};

use super::state::STATE;
use super::types::*;
use super::{c_api, entries_install, pins_verify};

/// Every swapped entry still holds our hook (C's wfire_owned).
pub fn module_owned() -> bool {
    let hook = c_api::hook_code();
    for i in 0..ENTRIES {
        if STATE.swapped.get() & (1 << i) != 0 && entries_install::entry(i).load_plain::<Address>() != hook {
            return false;
        }
    }
    true
}

/// Why the module no longer holds, in C's order; None while it holds.
fn failure_find() -> Option<&'static CStr> {
    if !module_owned() {
        Some(c"entry_changed")
    } else if !pins_verify::pins_verify() {
        Some(c"block_changed")
    } else if STATE.table_full.get() != 0 {
        Some(c"ordinal_table")
    } else {
        None
    }
}

/// Every gate tick on the main thread: false after any failure, counted once and kept (C's wfire_check).
pub fn module_verify() -> bool {
    // C's InterlockedCompareExchange64(&wfire_failures, 0, 0) as a read.
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if let Some(why) = failure_find() {
        STATE.stage.set(CText::of(why));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
