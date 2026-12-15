//! What the radar walk keeps, in C's statics' types (the tests and the kept C part read and set them by their C
//! names). The mode: interlocked (arm and restore write it, the radar thread turns it off in check mode); the
//! site's stage: UI thread (arm, restore) and the gate tick (check); the counters: the radar thread's walks.
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{CHECK_MAX, GrowFn, Mode, WalkFn};

/// The module's state (C's rwalk_* statics apart from the kept C part's site bytes and page).
#[repr(C, align(16))]
pub struct State {
    /// Mode::OFF / ON / CHECK (InterlockedExchange; a plain volatile read in the scan's call).
    pub mode: AtomicI32,
    /// 1 while the call site holds our call.
    pub installed: Cell<i32>,
    /// 1 once the stop gave X4's call back.
    pub restored: Cell<i32>,
    /// 1 while the per-tick check finds our call at the site.
    pub intact: Cell<i32>,
    /// The stage of arming, checking and restoring, for the status row.
    pub stage: Cell<CText>,
    /// The scan's calls that ran our walk.
    pub walks: AtomicI64,
    /// Children our walk visited.
    pub children: AtomicI64,
    /// Objects our walk took.
    pub taken: AtomicI64,
    /// Check mode: walks compared with X4's.
    pub checked: AtomicI64,
    /// Check mode: walks that differed from X4's.
    pub bad: AtomicI64,
    /// Descend answers taken from pinned constant functions.
    pub known: AtomicI64,
    /// Descend checks requiring the real filter in after mode.
    pub asked: AtomicI64,
    /// The class shortcuts are safe for this build.
    pub lean_pinned: Cell<i32>,
    /// A difference or a changed site: arming does not turn the mode on again.
    pub failures: Cell<u64>,
    /// Tests only: in place of X4's growth of a full vector.
    pub grow_test: Cell<Option<GrowFn>>,
    /// Tests only: in place of X4's walk.
    pub native_test: Cell<Option<WalkFn>>,
    /// Tests only: the view-cache bank (-1: the thread's own).
    pub bank_test: Cell<i32>,
    /// Check mode: this walk's own vector (the radar thread's alone).
    pub own: Cell<[usize; CHECK_MAX]>,
}

/// The one state.
pub static STATE: State = State {
    mode: AtomicI32::new(Mode::OFF.value()),
    installed: Cell::new(0),
    restored: Cell::new(0),
    intact: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    walks: AtomicI64::new(0),
    children: AtomicI64::new(0),
    taken: AtomicI64::new(0),
    checked: AtomicI64::new(0),
    bad: AtomicI64::new(0),
    known: AtomicI64::new(0),
    asked: AtomicI64::new(0),
    lean_pinned: Cell::new(0),
    failures: Cell::new(0),
    grow_test: Cell::new(None),
    native_test: Cell::new(None),
    bank_test: Cell::new(-1),
    own: Cell::new([0; CHECK_MAX]),
};
