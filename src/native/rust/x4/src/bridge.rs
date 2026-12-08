//! The C gate's side of the boundary (src/native/engine/x4/rust_bridge.h, compiled with -DX4_RUST_BRIDGE).
//!
//! The C unit keeps the one implementation of every gate-wide policy: the guarded read with its fast-read switch,
//! counters and original-byte view; the RVA map of the running X4 build; the pin check with its cache; the stack
//! walk through the gate's stubs; the gate's tick and threads. Rust calls these thin external wrappers and never
//! re-implements them.
use core::ffi::{c_char, c_int, c_void};

unsafe extern "C" {
    pub(crate) fn x4c_read(source: *const c_void, dest: *mut c_void, bytes: usize) -> c_int;
    pub(crate) fn x4c_rva(rva: usize) -> usize;
    pub(crate) fn x4c_rva900(rva: usize) -> usize;
    pub(crate) fn x4c_hash_ok(data: *const c_void, length: u32, expected: *const c_char) -> c_int;
    pub(crate) fn x4c_image() -> *mut u8;
    pub(crate) fn x4c_call_locked(
        lock: *mut c_void,
        body: extern "C" fn(*mut c_void) -> c_int,
        context: *mut c_void,
    ) -> c_int;
    pub(crate) fn x4c_unwind_capture(skip: u32, capacity: u32, frames: *mut *mut c_void) -> u16;
    pub(crate) fn x4c_row_widest() -> c_int;
    fn x4c_gate_tick() -> u64;
    fn x4c_gate_active() -> u32;
    fn x4c_gate_boot_mode() -> c_int;
    fn x4c_gate_boot_phase() -> c_int;
    fn x4c_gate_ui_thread() -> u32;
}

/// The gate's tick: the last admitted frame (`stats.issued`).
#[inline]
pub fn tick() -> u64 {
    // SAFETY: a plain getter of a C static.
    unsafe { x4c_gate_tick() }
}

/// The gate runs a session (`stats.active`).
#[inline]
pub fn active() -> u32 {
    // SAFETY: a plain getter of a C static.
    unsafe { x4c_gate_active() }
}

/// The gate's boot mode (`boot_mode`): loading a snapshot.
#[inline]
pub fn boot_mode() -> c_int {
    // SAFETY: a plain getter of a C static.
    unsafe { x4c_gate_boot_mode() }
}

/// The boot phase (`boot_phase`); 3 = the session's frames are admitted.
#[inline]
pub fn boot_phase() -> c_int {
    // SAFETY: a plain getter of a C static.
    unsafe { x4c_gate_boot_phase() }
}

/// X4's frame thread, the MoveWorker (`ui_thread`).
#[inline]
pub fn ui_thread() -> u32 {
    // SAFETY: a plain getter of a C static.
    unsafe { x4c_gate_ui_thread() }
}

/// Loading evaluations are not compared: rows start with the first admitted frame.
#[inline]
pub fn loading() -> bool {
    boot_mode() != 0 && boot_phase() != 3
}
