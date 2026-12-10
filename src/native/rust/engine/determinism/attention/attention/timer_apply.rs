//! X4's attention timer as the module runs it: the original behind thunk slot 576, or a C test's stand-in.
use x4::Address;

use super::c_api::{self, TimerFn};
use super::types::TIMER_SLOT;

/// X4's timer, callable on an object (C's `attention_fn original`).
#[derive(Clone, Copy)]
pub enum Original {
    /// X4's own timer through the thunk slot's copied prologue (C's `(attention_fn)(thunk + 576)`).
    Thunk,
    /// A timer C handed over (a test's stand-in).
    Given(TimerFn),
}

impl Original {
    /// A timer C handed over.
    pub fn of(timer: TimerFn) -> Self {
        Self::Given(timer)
    }

    /// Run X4's timer on `object` (C's `original(self)`). The thunk slot is looked up here, where C calls it: with
    /// no thunk page C jumps to a bad address, Rust stops on the expect (declared in the card).
    pub fn apply(self, object: Address) {
        let timer = match self {
            Self::Thunk => TIMER_SLOT.original::<TimerFn>().expect("attention thunk slot 576"),
            Self::Given(timer) => timer,
        };
        c_api::timer_run(timer, object);
    }
}
