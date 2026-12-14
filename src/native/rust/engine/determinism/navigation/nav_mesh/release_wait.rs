//! Coordinate completion of a background build with its release join.
use x4::{Address, os, thread};

use super::types::{RELEASE_WAIT, RELEASING};
use super::{c_api as c, timing, worker_gate};

/// A save at T flushes a build taken before T if it would otherwise release later.
pub fn effective() -> u64 {
    let release = c::release_tick.get();
    if c::win_on.get() != 0 && c::take.get() < c::win_from.get() && release > c::win_from.get() {
        c::win_from.get()
    } else {
        release
    }
}

/// A diagnostic delay applies only to a snapped, unreleased background build with a nonzero delay.
pub fn slow_down() {
    let ms = c::read_slow();
    if ms > 0
        && c::active.get() != 0
        && c::background.get() != 0
        && c::snapped.get() != 0
        && c::delay.get() != 0
        && c::build_released.get() == 0
    {
        c::slowed.set(c::slowed.get().wrapping_add(1));
        thread::sleep(ms as u32);
    }
}

/// Publish readiness before measuring the wait, charging an already-open release join for its stall.
fn start() -> i64 {
    c::thread_state.set(RELEASE_WAIT);
    if c::snapped.get() != 0 && c::take.get() > c::ready_take.get() {
        c::ready_take.set(c::take.get());
    }
    let start = os::performance_counter();
    if c::joining.get() != 0
        && c::join_tick.get() >= effective()
        && c::delay.get() != 0
        && c::join_opened() != 0
    {
        c::build_stall.set(timing::since(c::join_opened()));
    }
    start
}

/// Stop checks precede the due check. Read joining again after dropping the lock.
fn wait_due(cache: Address) -> bool {
    loop {
        if !worker_gate::gated() || c::failure_count() != 0 {
            return false;
        }
        if c::closed.get() == 0 && c::joining.get() == 0 {
            return false;
        }
        if worker_gate::stopping(cache) {
            worker_gate::shutdown();
            return false;
        }
        if c::resetting() {
            c::resets.set(c::resets.get().wrapping_add(1));
            worker_gate::stop(c"reset");
            return false;
        }
        if c::joining.get() != 0 && c::join_tick.get() >= effective() {
            return true;
        }
        c::leave();
        if c::joining.get() != 0 {
            thread::sleep(1);
        } else {
            worker_gate::poll();
        }
        c::enter();
    }
}

/// Retire the matching take even if the worker escaped without entering a release join.
fn finish(inside: bool, elapsed: u64) {
    c::build_wait.set(c::build_wait.get().wrapping_add(elapsed));
    c::wait_us.set(c::wait_us.get().wrapping_add(elapsed));
    let flushed = inside && c::take.get() < c::win_from.get() && c::release_tick.get() > c::join_tick.get();
    if flushed {
        c::flushed.set(c::flushed.get().wrapping_add(1));
    }
    if c::ag_take.get() != 0 && c::ag_take.get() == c::take.get() {
        c::ag_take.set(0);
        if flushed {
            c::agree_flushed.set(c::agree_flushed.get().wrapping_add(1));
        } else if inside {
            c::agree_capped.set(c::agree_capped.get().wrapping_add(1));
        }
        if inside && c::join_tick.get() > c::take.get() {
            c::delay.set(c::join_tick.get().wrapping_sub(c::take.get()));
        }
    }
    c::release_time.set(c::game_time.get());
    c::thread_state.set(RELEASING);
}

/// Return with the worker lock held, whether or not a release join was entered.
pub fn wait(cache: Address) -> bool {
    let begin = start();
    let inside = wait_due(cache);
    finish(inside, timing::since(begin));
    inside
}
