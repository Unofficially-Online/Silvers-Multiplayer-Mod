//! What MD resume RNG keeps. Arming and restore (kept C part): the frame thread; the ordinal table and the
//! sums: the loading thread inside X4's delay calls (one at a time); the counters and the ring index:
//! interlocked.
use x4::{AtomicI32, AtomicI64, Cell};

use super::types::{DrawRow, RING, Slot, TABLE};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while draws are keyed (InterlockedExchange; read by every call).
    pub active: AtomicI32,
    /// 1 once arming succeeded.
    pub armed: Cell<i32>,
    /// 1 while the call site holds our rel32.
    pub installed: Cell<i32>,
    /// 1 once the restore gave the call back.
    pub restored: Cell<i32>,
    /// The call site's rel32 to X4's evaluator.
    pub original_rel: Cell<i32>,
    /// The call site's rel32 to our thunk slot.
    pub patched_rel: Cell<i32>,
    /// The per-tick ordinal table (loading thread).
    pub slots: [Slot; TABLE],
    /// One row per keyed draw, by the interlocked `cursor`.
    pub ring: [DrawRow; RING],
    /// The tick the ordinal table belongs to (u64::MAX: none yet).
    pub slots_tick: Cell<u64>,
    /// Generator steps of all keyed draws whose steps are known.
    pub draws: Cell<u64>,
    /// Sum of the mixed keys.
    pub keyset: Cell<u64>,
    /// Sum of the mixed keys with their draw counts.
    pub drawset: Cell<u64>,
    /// Sum of the mixed keys with their delays.
    pub delayset: Cell<u64>,
    /// Every call of the keyed path.
    pub calls: AtomicI64,
    /// Draws that ran with a key.
    pub keyed: AtomicI64,
    /// Calls while not active.
    pub passed: AtomicI64,
    /// Keyed draws of cues whose path is refused.
    pub unnamed: AtomicI64,
    /// Keyed draws off the frame thread.
    pub threads: AtomicI64,
    /// Calls from another caller than Cue_ResumeAfterLoad's site.
    pub foreign: AtomicI64,
    /// Draws the ordinal table had no slot for.
    pub table_full: AtomicI64,
    /// Keyed draws whose steps are not known.
    pub draws_unknown: AtomicI64,
    /// Rows written (the next row's index).
    pub cursor: AtomicI64,
    /// Failures: no word, not a cue, a foreign caller, an unreadable time, a full table, an unwind (stop 87).
    pub failures: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    active: AtomicI32::new(0),
    armed: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    original_rel: Cell::new(0),
    patched_rel: Cell::new(0),
    slots: [const { Slot::new() }; TABLE],
    ring: [const { DrawRow::new() }; RING],
    slots_tick: Cell::new(u64::MAX),
    draws: Cell::new(0),
    keyset: Cell::new(0),
    drawset: Cell::new(0),
    delayset: Cell::new(0),
    calls: AtomicI64::new(0),
    keyed: AtomicI64::new(0),
    passed: AtomicI64::new(0),
    unnamed: AtomicI64::new(0),
    threads: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    table_full: AtomicI64::new(0),
    draws_unknown: AtomicI64::new(0),
    cursor: AtomicI64::new(0),
    failures: AtomicI64::new(0),
};
