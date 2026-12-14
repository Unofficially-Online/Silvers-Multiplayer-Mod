//! What Find order keeps. The install is written by the UI thread at arm and by the main thread at the stop; one
//! call's work and the rows only by the UI thread (a call is admitted only there); the counters from any thread
//! that calls a store (interlocked, or plain where the C adds plainly). Fields under C's names are test-visible.
use x4::{AtomicI32, AtomicI64, Cell, Ordering};

use super::types::{Entry, FindRow, MAX, RING, SCOPES, SPACE_MAX, ScopeEntry, Seen};

/// The install, one call's work, the rows and the counters (C's find_order.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The install at the two call sites.
    pub install: InstallState,
    /// One call's work buffers (UI thread).
    pub work: WorkState,
    /// The per-(tick, scope) ordinals (UI thread).
    pub scopes: Cell<[ScopeEntry; SCOPES]>,
    /// The tick the scope table holds (u64::MAX before the first call).
    pub scopes_tick: Cell<u64>,
    /// The census ring, one row per measured call (UI thread).
    pub ring: Cell<[FindRow; RING]>,
    /// The status row's counters.
    pub counters: Counters,
}

/// The install (C's find_order_active ... find_order_space_patched_rel).
#[repr(C)]
pub struct InstallState {
    /// 1 while the stores are measured (interlocked; C's volatile LONG).
    pub active: AtomicI32,
    /// 1 once arm succeeded.
    pub armed: Cell<i32>,
    /// 1 while the component finds' call goes to the thunk.
    pub installed: Cell<i32>,
    /// 1 when the restore put both calls back.
    pub restored: Cell<i32>,
    /// The armed mode (types::mode).
    pub mode: Cell<i32>,
    /// 1 while the range finds' call goes to the thunk.
    pub space_installed: Cell<i32>,
    /// The component finds' rel32 as X4 has it.
    pub original_rel: Cell<i32>,
    /// The component finds' rel32 aimed at the thunk slot.
    pub patched_rel: Cell<i32>,
    /// The range finds' rel32 as X4 has it.
    pub space_original_rel: Cell<i32>,
    /// The range finds' rel32 aimed at the thunk slot.
    pub space_patched_rel: Cell<i32>,
}

/// One call's work (C's find_order_work, _raw, _seen, _stamp, _space_nodes, _space_jumps): UI thread only.
#[repr(C)]
pub struct WorkState {
    /// The candidates kept, in canonical order after the measure.
    pub entries: Cell<[Entry; MAX]>,
    /// The candidates as X4 listed them (vector words, or the tree's Component* keys in walk order).
    pub raw: Cell<[usize; MAX]>,
    /// The first-occurrence table, cleared lazily by `stamp`.
    pub seen: Cell<[Seen; 2 * MAX]>,
    /// The current call's stamp in `seen`.
    pub stamp: Cell<u32>,
    /// The range tree's nodes in walk order.
    pub space_nodes: Cell<[usize; SPACE_MAX]>,
    /// The range tree's jumps in walk order.
    pub space_jumps: Cell<[i32; SPACE_MAX]>,
}

/// The status row's counters (C's volatile LONG64s).
#[repr(C)]
pub struct Counters {
    /// Store calls seen (interlocked).
    pub calls: AtomicI64,
    /// Calls measured in mode sort (interlocked).
    pub applied: AtomicI64,
    /// Calls measured in mode observe (interlocked).
    pub observed: AtomicI64,
    /// Calls passed through: not active, no session or mode off (interlocked).
    pub passed: AtomicI64,
    /// Calls on another thread than the UI thread (interlocked).
    pub threads: AtomicI64,
    /// Measured calls with no candidate (interlocked).
    pub empty: AtomicI64,
    /// Candidates measured (plain).
    pub candidates: AtomicI64,
    /// Repeats left out (plain).
    pub duplicates: AtomicI64,
    /// Candidates without a portable key (plain).
    pub unmapped: AtomicI64,
    /// Calls whose order or length changed (plain).
    pub reordered: AtomicI64,
    /// Two candidates with one key (interlocked).
    pub collisions: AtomicI64,
    /// Lists over the limit (interlocked).
    pub oversize: AtomicI64,
    /// Unreadable or inconsistent lists, failed writes (interlocked).
    pub unreadable: AtomicI64,
    /// Calls from another return address than the site (interlocked).
    pub foreign: AtomicI64,
    /// Rows written (interlocked; the next row's index).
    pub cursor: AtomicI64,
    /// Failures of every kind (interlocked).
    pub failures: AtomicI64,
    /// Candidates with a created key (plain).
    pub created: AtomicI64,
    /// Range find calls seen (interlocked).
    pub space_calls: AtomicI64,
    /// Range find candidates measured (plain).
    pub space_candidates: AtomicI64,
    /// Range find calls whose order changed (plain).
    pub space_reordered: AtomicI64,
}

/// The one Find order state.
pub static STATE: State = State {
    install: InstallState {
        active: AtomicI32::new(0),
        armed: Cell::new(0),
        installed: Cell::new(0),
        restored: Cell::new(0),
        mode: Cell::new(0),
        space_installed: Cell::new(0),
        original_rel: Cell::new(0),
        patched_rel: Cell::new(0),
        space_original_rel: Cell::new(0),
        space_patched_rel: Cell::new(0),
    },
    work: WorkState {
        entries: Cell::new([Entry::ZERO; MAX]),
        raw: Cell::new([0; MAX]),
        seen: Cell::new([Seen::ZERO; 2 * MAX]),
        stamp: Cell::new(0),
        space_nodes: Cell::new([0; SPACE_MAX]),
        space_jumps: Cell::new([0; SPACE_MAX]),
    },
    scopes: Cell::new([ScopeEntry::ZERO; SCOPES]),
    scopes_tick: Cell::new(u64::MAX),
    ring: Cell::new([FindRow::ZERO; RING]),
    counters: Counters {
        calls: AtomicI64::new(0),
        applied: AtomicI64::new(0),
        observed: AtomicI64::new(0),
        passed: AtomicI64::new(0),
        threads: AtomicI64::new(0),
        empty: AtomicI64::new(0),
        candidates: AtomicI64::new(0),
        duplicates: AtomicI64::new(0),
        unmapped: AtomicI64::new(0),
        reordered: AtomicI64::new(0),
        collisions: AtomicI64::new(0),
        oversize: AtomicI64::new(0),
        unreadable: AtomicI64::new(0),
        foreign: AtomicI64::new(0),
        cursor: AtomicI64::new(0),
        failures: AtomicI64::new(0),
        created: AtomicI64::new(0),
        space_calls: AtomicI64::new(0),
        space_candidates: AtomicI64::new(0),
        space_reordered: AtomicI64::new(0),
    },
};

/// C's InterlockedIncrement64 on a counter; the new value.
pub fn count(counter: &AtomicI64) -> i64 {
    counter.fetch_add(1, Ordering::SeqCst) + 1
}

/// C's plain `counter += n` on a volatile LONG64 (a load and a store, not one locked add).
pub fn add_plain(counter: &AtomicI64, n: i64) {
    counter.store(counter.load(Ordering::Relaxed).wrapping_add(n), Ordering::Relaxed);
}

/// C's InterlockedCompareExchange64(&counter, 0, 0) used as a read.
pub fn read(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// A failure of one kind: its counter and the total (C's find_order_fail).
pub fn fail(counter: &AtomicI64) {
    count(counter);
    count(&STATE.counters.failures);
}
