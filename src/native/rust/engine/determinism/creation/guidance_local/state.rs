//! What guidance local keeps. `on` is set by the arm (UI thread) and cleared at a failed boundary (main thread);
//! the counters are bumped by any allocating thread; armed and stage by the UI thread (stage also at a boundary).
use x4::{AtomicI32, AtomicI64, CText, Cell};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while the rules answer (C's volatile LONG, InterlockedExchange).
    pub on: AtomicI32,
    /// 1 once an arm succeeded (a rerun answers `on`).
    pub armed: Cell<i32>,
    /// The step that refused or failed, for the status row.
    pub stage: Cell<CText>,
    /// Allocations the md rule routed.
    pub md: AtomicI64,
    /// Allocations the route rule routed.
    pub route: AtomicI64,
    /// Stacks the rules left shared with an unnamed MD frame open.
    pub unnamed: AtomicI64,
}

/// The one instance.
pub static STATE: State = State {
    on: AtomicI32::new(0),
    armed: Cell::new(0),
    stage: Cell::new(CText::of(c"off")),
    md: AtomicI64::new(0),
    route: AtomicI64::new(0),
    unnamed: AtomicI64::new(0),
};
