//! The run's double tap on the session clock: X4's walking state handler reads the process's real time, which
//! differs per PC, so every replayed call of it runs under X4's time lock with the real time set to the
//! session's clock, put back before the lock is left (X4 reads the real time only under that lock).
use x4::data::timer;
use x4::guard;

use super::state::{STATE, count};
use super::types::kind;
use super::{at, c_api, fail_async};

/// A replayed call that takes the session clock: X4's walking state handler while armed (pfoot_replay_clock).
pub fn replay_clock(kind_of: u32, handler: x4::Address) -> bool {
    STATE.armed.is_set()
        && kind_of == kind::STATE
        && !handler.is_null()
        && handler == c_api::handler(c_api::STATE_HANDLER)
}

/// A replayed walking state call `handler(id, active)` on the session's clock (pfoot_replay_state).
pub fn replay_state(handler: x4::Address, id: i32, active: u8) {
    let mut now = 0.0f64;
    if c_api::time_now(&mut now) == 0 {
        fail_async(c"foot_clock");
        return;
    }
    let real_time = at(timer::global::REAL_TIME.rva);
    // C's __try/__finally: the real time back, then the lock left, on every exit of the handler.
    let swapped = || {
        let real = real_time.load_plain::<f64>();
        real_time.store_plain::<f64>(now);
        guard::finally(
            || c_api::call_state_handler(handler, id, active),
            || real_time.store_plain::<f64>(real),
        );
    };
    match c_api::time_lock() {
        Some(lock) => lock.with(swapped),
        None => swapped(),
    }
    count(&STATE.clock_calls);
}
