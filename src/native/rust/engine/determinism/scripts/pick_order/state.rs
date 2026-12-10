//! What Pick order keeps. The install is written by the UI thread at arming and by the main thread at the check and
//! the stop (the kept C part writes it through the C names); the counters by the picking thread (rows and failures
//! interlocked, the rest plain, as C adds them).
use x4::{AtomicI64, CText, Cell, Flag, OwnCells};

use super::c_api::{PlainFn, StateFn};
use super::types::{Mode, RING, RowCells};

/// The install, the window, the ring and the counters (C's pick_order.h statics; po_page stays C).
#[repr(C, align(16))]
pub struct State {
    /// The armed mode (the kept C arming sets it; the restore clears it).
    pub mode: Cell<Mode>,
    /// The four entries jump to our stubs (kept C arming and restore).
    pub installed: Flag,
    /// The restore put every target back.
    pub restored: Flag,
    /// Bit i: target i patched (kept C arming and restore).
    pub done: Cell<u32>,
    /// The ring of rows, allocated at the first arming (C tests put their own in).
    pub ring: Cell<Option<OwnCells<RowCells, RING>>>,
    /// Rows claimed (interlocked).
    pub rows: AtomicI64,
    /// Failures: a table whose pool or tree could not be held, a site or pin changed (interlocked).
    pub failures: AtomicI64,
    /// First tick of the row window (UI thread before arming).
    pub window_from: Cell<u64>,
    /// Last tick of the row window, 0 none (UI thread before arming).
    pub window_to: Cell<u64>,
    /// Picks seen (plain, by the picking thread).
    pub picks: Cell<u64>,
    /// Picks whose two walks chose different entries (plain).
    pub moved: Cell<u64>,
    /// Picks from tables of fewer than two entries (plain).
    pub small: Cell<u64>,
    /// The last step of arming, or why it failed, for the status row.
    pub stage: Cell<CText>,
    /// X4's plain generator as the C tests replace it (None in the game).
    pub plain: Cell<Option<PlainFn>>,
    /// X4's generator with a state as the C tests replace it (None in the game).
    pub state: Cell<Option<StateFn>>,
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
    picks: Cell::new(0),
    moved: Cell::new(0),
    small: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    plain: Cell::new(None),
    state: Cell::new(None),
};
