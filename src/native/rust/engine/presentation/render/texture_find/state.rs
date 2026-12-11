//! What texture find keeps: the jumps it writes, whether they stand, the stage and the counters (the UI thread at
//! arming, the main thread at the check and the stop; the switch flag is read by other modules' pin views on any
//! thread). The page and its data are C's (c_shared.h).
use core::ffi::{c_int, c_uint};

use x4::{AtomicI32, CText, Cell};

use super::types::SITE_BYTES;

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// Each site's jump to its stub: `jmp rel32`, then nops to the longer site's end.
    pub patched: Cell<[[u8; SITE_BYTES]; 2]>,
    /// 1 from the arming's first switch until the restore: other modules' pin views look at the sites (interlocked).
    pub any: AtomicI32,
    /// 1 while both jumps stand (from the arming to a clean restore).
    pub installed: Cell<c_int>,
    /// 1 after a clean restore.
    pub restored: Cell<c_int>,
    /// 1 while every check found both jumps.
    pub intact: Cell<c_int>,
    /// Switch attempts put off because a frozen thread was inside a site (the kept C switch counts them).
    pub busy: Cell<c_uint>,
    /// Checks that found a site changed.
    pub failures: Cell<u64>,
    /// The stage ("idle", "state", "pins", "page", "busy", "armed", "site_changed", "restore_foreign", "restored").
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    patched: Cell::new([[0; SITE_BYTES]; 2]),
    any: AtomicI32::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    intact: Cell::new(0),
    busy: Cell::new(0),
    failures: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
