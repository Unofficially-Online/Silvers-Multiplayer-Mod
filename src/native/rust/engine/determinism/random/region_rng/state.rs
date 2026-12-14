//! What region RNG keeps. Arming and the scope run on the UI thread (the simulation's walk); the counters are
//! atomic, read by the status row from any thread.
use x4::{AtomicI32, AtomicI64, Cell};

use super::types::{MEMO, Memo, OrdinalSlot, PassRow, RING, TABLE, Tally};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while the scope keys (C's volatile LONG, set with InterlockedExchange).
    pub active: AtomicI32,
    /// 1 once armed (never cleared: a rearm answers whether it holds).
    pub armed: Cell<i32>,
    /// 1 while U::Region's Move slot holds our hook.
    pub installed: Cell<i32>,
    /// 1 when the stop gave the slot back.
    pub restored: Cell<i32>,
    /// OBSERVE or KEY.
    pub mode: Cell<i32>,
    /// Open scopes on the UI thread (a nested Move runs natively).
    pub depth: Cell<i32>,
    /// The ordinal table's epoch (one per tick).
    pub epoch: Cell<u32>,
    /// The tick the epoch belongs to.
    pub epoch_tick: Cell<u64>,
    /// Generator steps of every scoped Move.
    pub draws: Cell<u64>,
    /// The per-tick ordinal table.
    pub slots: Cell<[OrdinalSlot; TABLE]>,
    /// The pass rows.
    pub ring: Cell<[PassRow; RING]>,
    /// This tick's sums.
    pub now: Cell<Tally>,
    /// The last finished tick's sums.
    pub last: Cell<Tally>,
    /// The atomic counters.
    pub counts: Counts,
    /// The field walk's memo, two ways a set by the region's address.
    pub memo: Cell<[Memo; MEMO]>,
}

/// The atomic counters (InterlockedIncrement64 / InterlockedAdd64 in C).
#[repr(C)]
pub struct Counts {
    /// Every Move through the hook.
    pub calls: AtomicI64,
    /// Moves with a saved ID and an ordinal.
    pub scoped: AtomicI64,
    /// Moves on a keyed word.
    pub keyed: AtomicI64,
    /// Moves outside admitted frames or while not active.
    pub passed: AtomicI64,
    /// Moves on another thread (native).
    pub threads: AtomicI64,
    /// Moves inside a Move (native).
    pub nested: AtomicI64,
    /// Regions without a saved ID.
    pub unmapped: AtomicI64,
    /// Moves the ordinal table had no slot for.
    pub table_full: AtomicI64,
    /// DamageFields seen by the scope's walks.
    pub fields_seen: AtomicI64,
    /// DamageFields past the cap.
    pub field_overflow: AtomicI64,
    /// DamageField passes.
    pub passes: AtomicI64,
    /// Moves whose steps were not known.
    pub draws_unknown: AtomicI64,
    /// Rows written so far.
    pub cursor: AtomicI64,
    /// Failed scopes (stop 93).
    pub failures: AtomicI64,
    /// Field walks done in full.
    pub walks: AtomicI64,
    /// Field walks answered from the memo.
    pub memo_hits: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    active: AtomicI32::new(0),
    armed: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    mode: Cell::new(0),
    depth: Cell::new(0),
    epoch: Cell::new(0),
    epoch_tick: Cell::new(u64::MAX),
    draws: Cell::new(0),
    slots: Cell::new([OrdinalSlot::ZERO; TABLE]),
    ring: Cell::new([PassRow::ZERO; RING]),
    now: Cell::new(Tally::ZERO),
    last: Cell::new(Tally::ZERO),
    counts: Counts {
        calls: AtomicI64::new(0),
        scoped: AtomicI64::new(0),
        keyed: AtomicI64::new(0),
        passed: AtomicI64::new(0),
        threads: AtomicI64::new(0),
        nested: AtomicI64::new(0),
        unmapped: AtomicI64::new(0),
        table_full: AtomicI64::new(0),
        fields_seen: AtomicI64::new(0),
        field_overflow: AtomicI64::new(0),
        passes: AtomicI64::new(0),
        draws_unknown: AtomicI64::new(0),
        cursor: AtomicI64::new(0),
        failures: AtomicI64::new(0),
        walks: AtomicI64::new(0),
        memo_hits: AtomicI64::new(0),
    },
    memo: Cell::new([Memo::ZERO; MEMO]),
};
