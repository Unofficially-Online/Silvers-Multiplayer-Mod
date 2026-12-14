//! What the module keeps: the timer period it set and how to release it, and the throttling flags it set (all
//! written on the UI thread: the Lua methods and the stop; no lock).
use core::ffi::{c_int, c_uint};

use x4::Cell;

use super::types::TimerPeriodFn;

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// winmm's timeEndPeriod, found when the period was armed.
    pub end_period: Cell<Option<TimerPeriodFn>>,
    /// The timer period set, in milliseconds.
    pub period_ms: Cell<c_uint>,
    /// 1 while the period is set.
    pub period_active: Cell<c_int>,
    /// The power throttling flags set (5 or 1), 0 before the first success.
    pub full_speed_flags: Cell<c_uint>,
}

/// The one state.
pub static STATE: State = State {
    end_period: Cell::new(None),
    period_ms: Cell::new(0),
    period_active: Cell::new(0),
    full_speed_flags: Cell::new(0),
};
