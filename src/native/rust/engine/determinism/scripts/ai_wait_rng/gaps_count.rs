//! The gap trace: generator steps one thread made between its Wait restores in one tick.
use x4::{Ordering, os};

use super::c_api::rng_steps;
use super::state::STATE;
use super::types::UNKNOWN_STEPS;

/// Steps since the thread's previous restore in this tick (0 for the first), counted; the trace moves to
/// `natural` (C's ai_wait_gap).
pub fn gap_count(tick: u64, natural: u64) -> u32 {
    let thread = os::thread_id();
    let mut steps = 0;
    if STATE.last_tick.get() == tick && STATE.last_thread.get() == thread && STATE.last.get() != natural {
        steps = rng_steps(STATE.last.get(), natural);
        STATE.gaps.fetch_add(1, Ordering::SeqCst);
        if steps == UNKNOWN_STEPS {
            STATE.gap_unknown.fetch_add(1, Ordering::SeqCst);
        } else {
            STATE.gap_draws.set(STATE.gap_draws.get().wrapping_add(u64::from(steps)));
        }
    }
    STATE.last_tick.set(tick);
    STATE.last_thread.set(thread);
    STATE.last.set(natural);
    steps
}
