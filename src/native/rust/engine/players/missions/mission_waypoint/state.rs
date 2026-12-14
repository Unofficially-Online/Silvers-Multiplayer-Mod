//! What the module keeps: the patch (UI thread, install and restore), each slot's waypoint (the slots' pass
//! writes, the property's call reads, both on the frame thread), the counters (interlocked, any thread) and
//! the tests' stand-ins.
use core::ffi::c_int;
use x4::patch::Stub;
use x4::{AtomicI64, CText, Cell, Global};

use super::types::{CopyFn, PAGE, RECORD_BYTES, RecordFn, RecordOp, SLOTS};

/// The counters of the status row.
#[repr(C)]
pub struct Counts {
    /// Reads answered from a slot's waypoint.
    pub answered: AtomicI64,
    /// Reads handed to X4's own reader.
    pub native: AtomicI64,
    /// Answers without a waypoint (NULL).
    pub none: AtomicI64,
    /// Slot waypoints computed.
    pub refreshes: AtomicI64,
    /// Slot scopes refused.
    pub refused: AtomicI64,
}

/// The tests' stand-ins for X4's functions and for the frame rule.
#[repr(C)]
pub struct Tests {
    /// In place of X4's record reader.
    pub original: Cell<Option<RecordFn>>,
    /// In place of X4's copy.
    pub copy: Cell<Option<CopyFn>>,
    /// In place of X4's route.
    pub route: Cell<Option<RecordOp>>,
    /// In place of X4's free.
    pub free: Cell<Option<RecordOp>>,
    /// >= 0: the frame rule's answer.
    pub frame: Cell<c_int>,
}

/// The module's state (C's file-scope variables, in C's order; the two records are their own statics).
#[repr(C, align(16))]
pub struct State {
    /// 1 while the property's call is ours.
    pub installed: Cell<c_int>,
    /// Why not: "off", "pins", "page", "site", "restore"; "-" installed.
    pub why: Cell<CText>,
    /// The page of the jump to the record function (made once, kept).
    pub page: Cell<Option<Stub<PAGE>>>,
    /// Our call at the site.
    pub patched: Cell<[u8; 5]>,
    /// X4's call at the site.
    pub original_call: Cell<[u8; 5]>,
    /// Slot k's waypoint (its runtime ID, as X4's record holds it), 0 none.
    pub id: Cell<[u64; SLOTS]>,
    /// The simulation mission it was computed for.
    pub mission: Cell<[u64; SLOTS]>,
    /// 1 once slot k's waypoint was computed.
    pub known: Cell<[c_int; SLOTS]>,
    /// The status row's counters.
    pub counts: Counts,
    /// The tests' stand-ins.
    pub tests: Tests,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"off")),
    page: Cell::new(None),
    patched: Cell::new([0; 5]),
    original_call: Cell::new([0; 5]),
    id: Cell::new([0; SLOTS]),
    mission: Cell::new([0; SLOTS]),
    known: Cell::new([0; SLOTS]),
    counts: Counts {
        answered: AtomicI64::new(0),
        native: AtomicI64::new(0),
        none: AtomicI64::new(0),
        refreshes: AtomicI64::new(0),
        refused: AtomicI64::new(0),
    },
    tests: Tests {
        original: Cell::new(None),
        copy: Cell::new(None),
        route: Cell::new(None),
        free: Cell::new(None),
        frame: Cell::new(-1),
    },
};

/// The record a read returns (16-byte aligned, as C's).
pub static ANSWER: Global<[u8; RECORD_BYTES]> = Global::new([0; RECORD_BYTES]);
/// The record a refresh computes (16-byte aligned, as C's).
pub static WORK: Global<[u8; RECORD_BYTES]> = Global::new([0; RECORD_BYTES]);
