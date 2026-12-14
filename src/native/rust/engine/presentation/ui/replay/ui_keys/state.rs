//! What the module keeps.
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::Cell;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Tests only: replaces the system's key-state call (C's `ui_key_override`).
    pub key_override: Cell<Option<extern "C" fn(c_int) -> i16>>,
    /// Tests only: 1 this process has the window in front, -1 another process has (0: ask the system).
    pub foreground_override: Cell<i32>,
    /// The window's place at the last poll: -1 unknown, 0 behind, 1 in front. Written by the UI thread.
    pub focus_was: Cell<i32>,
    /// The cursor-mode refreshes run (UI thread writes; tests read).
    pub focus_refreshes: AtomicI64,
    /// Tests only: runs in place of X4's cursor-mode refresh.
    pub focus_reset_test: Cell<Option<extern "C" fn()>>,
}

/// The one state.
pub static STATE: State = State {
    key_override: Cell::new(None),
    foreground_override: Cell::new(0),
    focus_was: Cell::new(-1),
    focus_refreshes: AtomicI64::new(0),
    focus_reset_test: Cell::new(None),
};
