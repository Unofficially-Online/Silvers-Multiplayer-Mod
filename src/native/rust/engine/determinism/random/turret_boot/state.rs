//! What turret boot keeps: arming and the stop on the UI thread; the counters are atomic (X4's ship moves call the
//! update on any thread).
use x4::{Address, AtomicI64, CText, Cell};

use super::types::UpdateFn;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 once gate.turret_boot() armed (never cleared).
    pub armed: Cell<i32>,
    /// 1 while the site calls our trampoline (set before the swap: a call that reaches it already decides).
    pub installed: Cell<i32>,
    /// Why the last arming or the stop failed ("-": none).
    pub why: Cell<CText>,
    /// Why the gate tick's check failed ("-": none).
    pub check_why: Cell<CText>,
    /// The near page with the trampoline (kept C allocates and writes it).
    pub page: Cell<Address>,
    /// The five bytes the site was patched with (kept C writes them).
    pub patched: Cell<[u8; 5]>,
    /// Every call of the update through the site.
    pub calls: AtomicI64,
    /// Calls that ran X4's update.
    pub run: AtomicI64,
    /// Calls skipped before the first admitted step.
    pub skipped: AtomicI64,
    /// Calls on another thread than the UI thread (X4's update ran).
    pub foreign: AtomicI64,
    /// Tests: X4's update (C's tboot_original_test; None = X4's own).
    pub original_test: Cell<Option<UpdateFn>>,
}

/// The one state.
pub static STATE: State = State {
    armed: Cell::new(0),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    page: Cell::new(Address::NULL),
    patched: Cell::new([0; 5]),
    calls: AtomicI64::new(0),
    run: AtomicI64::new(0),
    skipped: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    original_test: Cell::new(None),
};
