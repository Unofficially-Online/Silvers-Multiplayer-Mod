//! What parked keeps: arming, the per-step branch, the counters and the status texts (main thread); whether the
//! byte is ours (the main thread writes, the shared fingerprint copy reads it on any thread).
use core::ffi::{c_int, c_uint};

use x4::{AtomicI32, AtomicI64, CText, Cell};

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// 1 once gate.parked armed it; main thread.
    pub armed: Cell<c_int>,
    /// The pin's answer, checked once: 0 not yet, 1 X4's bytes, -1 not; main thread.
    pub pins_checked: Cell<c_int>,
    /// One picture every `stride` steps (0 none); main thread.
    pub stride: Cell<c_uint>,
    /// 1 while the branch byte is ours (interlocked).
    pub patched: AtomicI32,
    /// Failed checks (interlocked).
    pub failures: AtomicI64,
    /// Steps without a picture; main thread.
    pub skipped: Cell<u64>,
    /// Steps with a picture; main thread.
    pub drawn: Cell<u64>,
    /// The last failure's name ("-" none).
    pub why: Cell<CText>,
    /// The stage ("off", "armed", "active", "failed", "restored", "restore_failed").
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    armed: Cell::new(0),
    pins_checked: Cell::new(0),
    stride: Cell::new(0),
    patched: AtomicI32::new(0),
    failures: AtomicI64::new(0),
    skipped: Cell::new(0),
    drawn: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    stage: Cell::new(CText::of(c"off")),
};
