//! The gate tick's check (stop 94 on a failure) and the code check (C's bullet_cadence_check,
//! bullet_cadence_owned).
use core::ffi::CStr;
use core::sync::atomic::Ordering;

use x4::CText;

use super::state::STATE;
use super::types::*;
use super::{c_api, dll_find, pins_verify, site_read};

/// Why the module no longer holds, in C's order; None while it holds.
#[allow(clippy::if_same_then_else)]
fn failure_find() -> Option<&'static CStr> {
    // C's two site tests stay two branches: each reads the site only when its own flag test holds.
    if dll_find::foreign_dll_find() {
        Some(c"foreign_module")
    } else if STATE.patched.is_set() && site_read::site_read() != PATCHED {
        Some(c"site_changed")
    } else if !STATE.patched.is_set() && site_read::site_read() != ORIGINAL {
        Some(c"site_changed")
    } else if !pins_verify::block_verify() {
        Some(c"block_changed")
    } else if c_api::bullet_installed() == 0 || c_api::bullet_owned() == 0 {
        Some(c"bullet_module")
    } else {
        None
    }
}

/// Every gate tick on the main thread: false after any failure, counted once and kept (C's
/// bullet_cadence_check).
pub fn module_verify() -> bool {
    // C's InterlockedCompareExchange64(&failures, 0, 0) as a read.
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

/// The site holds our jmp, or nothing is patched (C's bullet_cadence_owned).
pub fn module_owned() -> bool {
    !STATE.patched.is_set() || site_read::site_read() == PATCHED
}
