//! What mode tint keeps. Written on the UI (frame) thread; the status row may read it from any thread.
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::{CText, Cell, Flag};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The pins were checked (once; C tests clear it to check again).
    pub pins_checked: Flag,
    /// The pins' answer; dropped for good by a fault while tinting.
    pub pins_ok: Flag,
    /// The last activity applied (-1 none yet).
    pub last_activity: Cell<i32>,
    /// Colours set.
    pub sets: AtomicI64,
    /// X4 resets made.
    pub resets: AtomicI64,
    /// Calls refused (wrong slot, thread or activity, pins, a fault).
    pub refused: AtomicI64,
    /// Why the last call refused, "-" none (C tests set NULL).
    pub why: Cell<CText>,
    /// Tests only: answers this client's own slot in place of the gate's.
    pub own_slot_test: Cell<Option<extern "C" fn() -> c_int>>,
}

/// The one state.
pub static STATE: State = State {
    pins_checked: Flag::new(false),
    pins_ok: Flag::new(false),
    last_activity: Cell::new(-1),
    sets: AtomicI64::new(0),
    resets: AtomicI64::new(0),
    refused: AtomicI64::new(0),
    why: Cell::new(CText::of(c"-")),
    own_slot_test: Cell::new(None),
};
