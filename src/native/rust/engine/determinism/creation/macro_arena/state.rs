//! What macro arena keeps. Arming, restore and the tables' allocation are kept C on the UI thread; the slot
//! counters are written under the lock by whichever thread creates or deletes macros; the audit by the UI thread.
use x4::sync::SrwLock;
use x4::{Address, AtomicI64, CText, Cell, OwnCells, OwnTable};

use super::c_api::{AllocFn, AttrFn, FreeFn};
use super::types::{AUDIT_ENTRIES, AuditEntry, Entry, RING, RowCells, TABLE};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while the sites are ours (kept C arm and restore).
    pub installed: Cell<i32>,
    /// 1 once the restore put the allocation sites back (kept C).
    pub restored: Cell<i32>,
    /// 1 when the free route stayed at the restore (kept C).
    pub free_kept: Cell<i32>,
    /// One bit per rewritten site (kept C).
    pub done: Cell<u32>,
    /// The stubs' near page (kept C allocates and writes it).
    pub page: Cell<Address>,
    /// The arena's first byte (kept C reserves it at the arm).
    pub base: Cell<Address>,
    /// The slot table (kept C allocates it at the arm; tests swap their own).
    pub table: Cell<Option<OwnTable<Entry, TABLE>>>,
    /// The row ring (kept C allocates it at the arm).
    pub ring: Cell<Option<OwnCells<RowCells, RING>>>,
    /// The audit walk's entries (kept C allocates them at the arm).
    pub audit_entries: Cell<Option<OwnTable<AuditEntry, AUDIT_ENTRIES>>>,
    /// Guards the slot table and its counters (exclusive to place and free, shared to audit).
    pub lock: SrwLock,
    /// Rows written so far (interlocked).
    pub rows: AtomicI64,
    /// Failures: a fallback, an audit that found a stray macro, a lost site (interlocked; stops the gate).
    pub failures: AtomicI64,
    /// The slots' counters.
    pub counts: Counts,
    /// The last audit's results.
    pub audit: Audit,
    /// The last step that refused or failed, for the status row.
    pub stage: Cell<CText>,
    /// Tests' stand-in for X4's allocation (C's ma_native_alloc).
    pub native_alloc: Cell<Option<AllocFn>>,
    /// Tests' stand-in for X4's free (C's ma_native_free).
    pub native_free: Cell<Option<FreeFn>>,
    /// Tests' stand-in for X4's attribute reader (C's ma_attr).
    pub attr: Cell<Option<AttrFn>>,
}

/// The slots' counters: under the lock, except `ui` and `fallback` (any thread, as in C).
#[repr(C)]
pub struct Counts {
    /// Macros placed in a slot.
    pub created: Cell<u64>,
    /// Arena macros freed.
    pub freed: Cell<u64>,
    /// Arena macros alive now.
    pub live: Cell<u64>,
    /// UI temporaries sent to the heap.
    pub ui: Cell<u64>,
    /// Database macros sent to the heap.
    pub fallback: Cell<u64>,
    /// Macros placed after their own slot held another id.
    pub collisions: Cell<u64>,
    /// Macros placed after a live macro had their id.
    pub duplicates: Cell<u64>,
    /// Slots given out (table entries in use).
    pub unique: Cell<u64>,
    /// Frees of an arena address without a live macro.
    pub bad_free: Cell<u64>,
}

/// The audit's results, written by the UI thread.
#[repr(C)]
pub struct Audit {
    /// Macros the last walk saw.
    pub db: Cell<u64>,
    /// Of them outside the arena.
    pub outside: Cell<u64>,
    /// Of them at a slot their id does not lead to.
    pub misplaced: Cell<u64>,
    /// Of them at a slot probed from their id's.
    pub probed: Cell<u64>,
    /// Audits run.
    pub audits: Cell<u64>,
    /// Walks that ended early.
    pub partial: Cell<u64>,
    /// The tick of the next audit.
    pub next_audit: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    free_kept: Cell::new(0),
    done: Cell::new(0),
    page: Cell::new(Address::NULL),
    base: Cell::new(Address::NULL),
    table: Cell::new(None),
    ring: Cell::new(None),
    audit_entries: Cell::new(None),
    lock: SrwLock::new(),
    rows: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    counts: Counts {
        created: Cell::new(0),
        freed: Cell::new(0),
        live: Cell::new(0),
        ui: Cell::new(0),
        fallback: Cell::new(0),
        collisions: Cell::new(0),
        duplicates: Cell::new(0),
        unique: Cell::new(0),
        bad_free: Cell::new(0),
    },
    audit: Audit {
        db: Cell::new(0),
        outside: Cell::new(0),
        misplaced: Cell::new(0),
        probed: Cell::new(0),
        audits: Cell::new(0),
        partial: Cell::new(0),
        next_audit: Cell::new(0),
    },
    stage: Cell::new(CText::of(c"idle")),
    native_alloc: Cell::new(None),
    native_free: Cell::new(None),
    attr: Cell::new(None),
};
