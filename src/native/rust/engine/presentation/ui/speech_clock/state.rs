//! What the speech clock keeps. Written on the UI thread at arming, on the main thread afterwards, and by a
//! joiner's admission (session/join/join/admit.h writes set, set_tick, before_bits and stage).
use core::sync::atomic::AtomicI64;

use x4::{CText, Cell, Flag};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Armed for this session (UI thread, before the first tick); gate.c checks it every tick.
    pub armed: Flag,
    /// The clock was set (by the frame before tick 1, or by a joiner's admission).
    pub set: Flag,
    /// The gate tick at which the clock was set.
    pub set_tick: Cell<u64>,
    /// The clock's bits before the set, or when it was found past the value.
    pub before_bits: Cell<u64>,
    /// Failures (pins changed, clock past the value); any one stops the session at the next tick.
    pub failures: AtomicI64,
    /// The last stage: "idle", "armed", "pins", "pins_changed", "past_value", "set", "join" (C tests set NULL).
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    set: Flag::new(false),
    set_tick: Cell::new(0),
    before_bits: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
