//! What Loadout order keeps. The install is written by the UI thread at arming and by the main thread at the check
//! and the stop (the kept C part writes it through the C names); the counters by the threads that evaluate a
//! station (rows and failures interlocked, the rest plain, as C adds them). Fields under C's names are test-visible.
use x4::{AtomicI64, CText, Cell, Flag, OwnCells};

use super::c_api::NativeFn;
use super::types::{CALLS, Mode, RING, RowCells};

/// The install, the window, the ring and the counters (C's loadout_order.h statics; ll_page and ll_current stay C).
#[repr(C, align(16))]
pub struct State {
    /// The armed mode (the kept C arming sets it; the restore clears it).
    pub mode: Cell<Mode>,
    /// The call stubs and rest-loop detours are in place (kept C arming and restore).
    pub installed: Flag,
    /// The restore put every site back.
    pub restored: Flag,
    /// Bit i: call i is ours; bit CALLS + j: rest loop j is ours (kept C arming and restore).
    pub done: Cell<u32>,
    /// The ring of rows, allocated at the first arming (C tests put their own in).
    pub ring: Cell<Option<OwnCells<RowCells, RING>>>,
    /// Rows claimed (interlocked).
    pub rows: AtomicI64,
    /// Failures: an order that could not be set, a site or pin changed (interlocked).
    pub failures: AtomicI64,
    /// First tick of the row window (UI thread before arming).
    pub window_from: Cell<u64>,
    /// Last tick of the row window, 0 none (UI thread before arming).
    pub window_to: Cell<u64>,
    /// Calls per site (plain, by the evaluating thread).
    pub calls: Cell<[u64; CALLS]>,
    /// Rest loops that had a remainder to give out (plain).
    pub rests: Cell<u64>,
    /// Of those, the ones where the canonical order gave it to other macros (plain).
    pub moved: Cell<u64>,
    /// Maps relinked in ID order (plain).
    pub relinked: Cell<u64>,
    /// Where arming or the last failure stopped, for the status row.
    pub stage: Cell<CText>,
    /// X4's functions as the C tests replace them (all None in the game).
    pub native: Cell<[NativeFn; CALLS]>,
}

/// The one state.
pub static STATE: State = State {
    mode: Cell::new(Mode::OFF),
    installed: Flag::new(false),
    restored: Flag::new(false),
    done: Cell::new(0),
    ring: Cell::new(None),
    rows: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    window_from: Cell::new(0),
    window_to: Cell::new(0),
    calls: Cell::new([0; CALLS]),
    rests: Cell::new(0),
    moved: Cell::new(0),
    relinked: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    native: Cell::new([None; CALLS]),
};
