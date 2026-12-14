//! What dock store keeps. Armed and stopped on the UI thread, checked on the gate thread; the counters and the
//! refusals are written by the rule on the simulation thread; the tests set every field.
use x4::patch::CodePage;
use x4::{AtomicI64, CText, Cell};

use super::types::{CALL_BYTES, PAGE, SITES, SLOT_ROWS, WHYS};

/// A refusal: why, for which slot, at which tick (C's dks_refusal).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Refusal {
    /// The reason (ABOARD, PAD, LAST).
    pub why: u32,
    /// The pilot slot of the player the ship stayed for (0: none yet).
    pub slot: u32,
    /// The issued tick.
    pub tick: u64,
}

/// No refusal yet.
pub const NO_REFUSAL: Refusal = Refusal { why: 0, slot: 0, tick: 0 };

/// Dock store's state (C's dks_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The nine calls go through our rules (C's int).
    pub installed: Cell<i32>,
    /// Count only, answer X4's (C's int, the Lua flag).
    pub observe: Cell<i32>,
    /// Why the arming or the restore failed ("-" none).
    pub why: Cell<CText>,
    /// Why the tick check failed ("-" none).
    pub check_why: Cell<CText>,
    /// The page near the image with the two trampolines (allocated once and kept).
    pub page: Cell<Option<CodePage<PAGE>>>,
    /// The five bytes written at each call.
    pub patched: Cell<[[u8; CALL_BYTES]; SITES]>,
    /// The rule's calls (Interlocked).
    pub calls: AtomicI64,
    /// X4's "may" answers seen (Interlocked).
    pub allowed: AtomicI64,
    /// Refusals per reason (Interlocked).
    pub refused: [AtomicI64; WHYS],
    /// Refusals per pilot slot (Interlocked).
    pub slots: [AtomicI64; SLOT_ROWS],
    /// The first refusal.
    pub first: Cell<Refusal>,
    /// The last refusal.
    pub last: Cell<Refusal>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    observe: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    page: Cell::new(None),
    patched: Cell::new([[0; CALL_BYTES]; SITES]),
    calls: AtomicI64::new(0),
    allowed: AtomicI64::new(0),
    refused: [const { AtomicI64::new(0) }; WHYS],
    slots: [const { AtomicI64::new(0) }; SLOT_ROWS],
    first: Cell::new(NO_REFUSAL),
    last: Cell::new(NO_REFUSAL),
};
