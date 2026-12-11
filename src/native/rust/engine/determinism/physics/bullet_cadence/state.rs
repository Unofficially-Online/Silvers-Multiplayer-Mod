//! Everything the module keeps, in C's statics' types (tests read them by their C names through c_api.rs).
//! Owners: the UI thread arms; the MoveWorkers count (plain, as C); the main thread checks and restores; active
//! and failures are Interlocked.
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::*;

/// The module's state (C's bullet_cadence_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The armed mode (types::mode; any int a test writes).
    pub mode: Cell<i32>,
    /// Armed and not yet restored.
    pub installed: Flag,
    /// The stop put the site back (or found nothing to put back).
    pub restored: Flag,
    /// The site holds our jmp.
    pub patched: Flag,
    /// The Move wrapper samples (Interlocked; the restore clears it first).
    pub active: AtomicI32,
    /// This admitted frame's counters, per kind.
    pub frame: [Counts; KINDS],
    /// The counters since arming, per kind.
    pub total: [Counts; KINDS],
    /// The admitted frame `frame` counts (u64::MAX: none yet).
    pub tick: Cell<u64>,
    /// The first frame with a test whose next one waits (0: none).
    pub first_later: Cell<u64>,
    /// Samples or bullets that could not be read.
    pub unreadable: Cell<u64>,
    /// Failed checks (Interlocked); one stops the gate.
    pub failures: AtomicI64,
    /// The last stage, or why arming or a check failed.
    pub stage: Cell<CText>,
}

/// The one instance.
pub static STATE: State = State {
    mode: Cell::new(mode::OFF),
    installed: Flag::new(false),
    restored: Flag::new(false),
    patched: Flag::new(false),
    active: AtomicI32::new(0),
    frame: [const { Counts::zero() }; KINDS],
    total: [const { Counts::zero() }; KINDS],
    tick: Cell::new(u64::MAX),
    first_later: Cell::new(0),
    unreadable: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
