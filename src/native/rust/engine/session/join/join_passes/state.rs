//! What join passes keeps. The main thread writes at the admission; the UI thread arms before the first step and
//! reads the status row (no lock, as C).
use x4::{CText, Cell, Flag};

use super::c_api::ExtraFn;

/// The module's state (C's join_passes.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The pass of T is armed (arm; tests).
    pub armed: Flag,
    /// The pass of T ran to its end (admit).
    pub done: Flag,
    /// What the last admission did, or the step that failed (admit; tests).
    pub why: Cell<CText>,
    /// Microseconds the pass of T took (admit).
    pub wait_us: Cell<u64>,
    /// MoveWorker kicks made (the two kicks).
    pub kicks: Cell<u64>,
    /// Steps of the pass of T passed (admit).
    pub steps: Cell<u64>,
    /// The admission's extra write before the passes (join_pctl's arming sets it; tests).
    pub extra: Cell<Option<ExtraFn>>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    done: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    wait_us: Cell::new(0),
    kicks: Cell::new(0),
    steps: Cell::new(0),
    extra: Cell::new(None),
};
