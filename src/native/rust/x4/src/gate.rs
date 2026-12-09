//! The gate's own state as modules read it: the tick, whether a session runs, the boot, the frame thread.
use crate::{bridge, os};

/// The gate's tick: the last admitted frame (C's `stats.issued`).
#[inline]
pub fn tick() -> u64 {
    bridge::tick()
}

/// A session runs (C's `stats.active != 0`).
#[inline]
pub fn active() -> bool {
    bridge::active() != 0
}

/// The boot mode (C's `boot_mode`; non-zero: loading a snapshot).
#[inline]
pub fn boot_mode() -> i32 {
    bridge::boot_mode()
}

/// The boot phase (C's `boot_phase`; 3 = the session's frames are admitted).
#[inline]
pub fn boot_phase() -> i32 {
    bridge::boot_phase()
}

/// A snapshot is loading and its frames are not admitted yet.
#[inline]
pub fn loading() -> bool {
    bridge::loading()
}

/// X4's frame thread, the MoveWorker (C's `ui_thread`).
#[inline]
pub fn frame_thread() -> u32 {
    bridge::ui_thread()
}

/// The caller runs on the frame thread (C's `GetCurrentThreadId() == ui_thread`).
#[inline]
pub fn on_frame_thread() -> bool {
    os::thread_id() == frame_thread()
}

/// C's `accept_ui()`: the caller is the frame thread, or (while a snapshot's first frames run) becomes it. The
/// common answer (already the frame thread) is read inline; every other case is C's own function.
#[inline(always)]
pub fn accept_frame_thread() -> bool {
    on_frame_thread() || bridge::accept_ui() != 0
}
