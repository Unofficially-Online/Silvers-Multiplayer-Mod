//! What exact reciprocal keeps. Armed, checked and restored on the UI and gate threads; `patched` and `any` are
//! read by the gate's patch view on any thread; the tests set the originals, the region and the counters.
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{MAX_WINDOW, WINDOWS};

/// Exact reciprocal's state (C's xrcp_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The trampoline region near X4's code (allocated once and kept; a test frees it and sets it NULL).
    pub region: Cell<Address>,
    /// The region's size in bytes, set with its allocation.
    pub region_bytes: Cell<usize>,
    /// Each window's bytes as X4 had them, read by the pins.
    pub original: Cell<[[u8; MAX_WINDOW]; WINDOWS]>,
    /// 1 while window i holds our jump (C's volatile bytes; plain cells here, the core has no byte-atomic C field):
    /// the switch writes them with the other threads frozen, the patch view reads them on any thread.
    pub patched: Cell<[u8; WINDOWS]>,
    /// Each trampoline's emitted bytes (the offline check's export reads them).
    pub sizes: Cell<[u8; WINDOWS]>,
    /// A window may hold our jump: the gate's patch view is on (Interlocked).
    pub any: AtomicI32,
    /// The windows hold our jumps.
    pub installed: Flag,
    /// The last restore put every window back.
    pub restored: Flag,
    /// Switch tries that found a thread inside a window.
    pub busy: Cell<u32>,
    /// Switch tries.
    pub attempts: Cell<u32>,
    /// Failures; the tick check stops the gate on any (Interlocked).
    pub failures: AtomicI64,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    region: Cell::new(Address::NULL),
    region_bytes: Cell::new(0),
    original: Cell::new([[0; MAX_WINDOW]; WINDOWS]),
    patched: Cell::new([0; WINDOWS]),
    sizes: Cell::new([0; WINDOWS]),
    any: AtomicI32::new(0),
    installed: Flag::new(false),
    restored: Flag::new(false),
    busy: Cell::new(0),
    attempts: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
