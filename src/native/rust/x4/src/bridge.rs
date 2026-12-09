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
    pub(crate) fn x4c_try(
        guard: *mut crate::guard::CGuard,
        body: extern "C" fn(*mut c_void),
        context: *mut c_void,
    ) -> c_int;
    pub(crate) fn x4c_try_finally(
        body: extern "C" fn(*mut c_void),
        cleanup: extern "C" fn(*mut c_void),
        context: *mut c_void,
    );
    pub(crate) fn x4c_try_finally_flow(
        body: extern "C" fn(*mut c_void),
        cleanup: extern "C" fn(*mut c_void, c_int),
        context: *mut c_void,
    );
    pub(crate) fn x4c_row_widest() -> c_int;
    pub(crate) fn x4c_format_f64(out: *mut c_char, room: usize, format: *const c_char, value: f64) -> c_int;
    pub(crate) fn x4c_format_f64_precision(
        out: *mut c_char,
        room: usize,
        format: *const c_char,
        precision: c_int,
        value: f64,
    ) -> c_int;
    pub(crate) fn x4c_format_u32(out: *mut c_char, room: usize, format: *const c_char, value: u32) -> c_int;
    pub(crate) fn x4c_format_i32(out: *mut c_char, room: usize, format: *const c_char, value: i32) -> c_int;
    pub(crate) fn x4c_format_u64(out: *mut c_char, room: usize, format: *const c_char, value: u64) -> c_int;
    pub(crate) fn x4c_format_i64(out: *mut c_char, room: usize, format: *const c_char, value: i64) -> c_int;
    pub(crate) fn x4c_format_text(
        out: *mut c_char,
        room: usize,
        format: *const c_char,
        text: *const c_char,
    ) -> c_int;
    pub(crate) fn x4c_format_text_precision(
        out: *mut c_char,
        room: usize,
        format: *const c_char,
        precision: c_int,
        text: *const c_char,
    ) -> c_int;
    pub(crate) fn x4c_srow_done(name: *const c_char, out: *mut c_char, capacity: usize, n: c_int) -> c_int;
    pub(crate) fn x4c_lua_tonumber(lua: *mut c_void, index: c_int) -> f64;
    pub(crate) fn x4c_lua_tolstring(lua: *mut c_void, index: c_int, length: *mut usize) -> *const c_char;
    pub(crate) fn x4c_lua_touserdata(lua: *mut c_void, index: c_int) -> *mut c_void;
    pub(crate) fn x4c_lua_has_touserdata() -> c_int;
    pub(crate) fn x4c_lua_pushnumber(lua: *mut c_void, value: f64);
    pub(crate) fn x4c_lua_pushnil(lua: *mut c_void);
    pub(crate) fn x4c_lua_pushlstring(lua: *mut c_void, text: *const c_char, length: usize);
    pub(crate) fn x4c_lua_createtable(lua: *mut c_void, array: c_int, hash: c_int);
    pub(crate) fn x4c_lua_setfield(lua: *mut c_void, index: c_int, key: *const c_char);
    pub(crate) fn x4c_lua_has_rawseti() -> c_int;
    pub(crate) fn x4c_lua_rawseti(lua: *mut c_void, index: c_int, n: c_int);
    pub(crate) fn x4c_require(
        needs: *const *const crate::facts::Function,
        count: u32,
        copy: *mut u8,
        capacity: usize,
    ) -> c_int;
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
