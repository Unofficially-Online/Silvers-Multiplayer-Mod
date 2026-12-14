//! What the step observer keeps: the rows and their count (UI thread only), the patch words and flags (the boot
//! and the stop). C-named fields are test-visible.
use x4::Cell;

use super::types::{LIMIT, StepSample};

/// The rows and the patch (C's interrupt_step.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's interrupt_steps).
    pub steps: Cell<[StepSample; LIMIT]>,
    /// Rows in `steps` (C's interrupt_step_count).
    pub count: Cell<u32>,
    /// Rows ever written (C's interrupt_step_calls).
    pub calls: Cell<u64>,
    /// The step entry's 8 bytes as X4 has them (C's interrupt_step_original_word).
    pub original_word: Cell<u64>,
    /// The step entry's 8 bytes with our jump (C's interrupt_step_patched_word).
    pub patched_word: Cell<u64>,
    /// 1 while the entry jumps to our thunk (C's interrupt_step_installed).
    pub installed: Cell<i32>,
    /// 1 when the last restore put X4's word back (C's interrupt_step_restored).
    pub restored: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    steps: Cell::new([StepSample::ZERO; LIMIT]),
    count: Cell::new(0),
    calls: Cell::new(0),
    original_word: Cell::new(0),
    patched_word: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
};
