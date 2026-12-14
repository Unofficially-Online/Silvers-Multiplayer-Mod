//! Stage 4d. X4MP_UI_LOCKS=1 samples the existing AutoIDMap critical section in Move.
//! This covers our local AssignNewID and corrected Remove wrappers only. It cannot establish that
//! arbitrary engine readers take the same lock. Never unlock early or decide a route on elapsed time.
use core::sync::atomic::Ordering::{Acquire, Relaxed, Release};

use x4::sync::X4Lock;
use x4::{AtomicU32, AtomicU64, Row, gate, net, os};

use crate::determinism::attention::view_points::c_api as view;

/// Set only after the local lists are built.
static ENABLED: AtomicU32 = AtomicU32::new(0);
/// Completed acquisitions inside a UI Move on its own thread.
static CALLS: AtomicU64 = AtomicU64::new(0);
/// Time between the request and entry into the protected body.
static WAIT: AtomicU64 = AtomicU64::new(0);
/// Time inside the protected body, including the engine call.
static HOLD: AtomicU64 = AtomicU64::new(0);
/// Longest wait, including scheduling delays.
static MAX_WAIT: AtomicU64 = AtomicU64::new(0);
/// Calls by another thread while Move depth is positive, regardless of actual contention.
static OTHER: AtomicU64 = AtomicU64::new(0);

/// Only an exact opt-in enables the clocks.
pub(super) fn install() {
    restore();
    let mut value = [0; 2];
    if net::environment_variable(c"X4MP_UI_LOCKS", &mut value) == 1 && value[0] == b'1' {
        for count in [&CALLS, &WAIT, &HOLD, &MAX_WAIT, &OTHER] {
            count.store(0, Relaxed);
        }
        ENABLED.store(1, Release);
    }
}

/// Stop sampling when Remove is disarmed.
pub(super) fn restore() {
    ENABLED.store(0, Release);
}

/// Keep Windows' last error as observed by the next call.
fn clock() -> u64 {
    let error = os::last_error();
    let ns = os::now_ns();
    os::set_last_error(error);
    ns
}

/// One unchanged lock/body/unlock, even for a probe within Move or a concurrent caller.
pub(super) fn plain<R>(lock: X4Lock, body: impl FnOnce() -> R) -> R {
    if ENABLED.load(Acquire) == 0 || view::ui_move_depth() <= 0 {
        return lock.plain(body);
    }
    if !gate::on_frame_thread() {
        OTHER.fetch_add(1, Relaxed);
        return lock.plain(body);
    }
    if view::probe_frame() != 0 {
        return lock.plain(body);
    }
    let start = clock();
    let (result, entered, end) = lock.plain(|| {
        let entered = clock();
        (body(), entered, clock())
    });
    let wait = entered.saturating_sub(start);
    CALLS.fetch_add(1, Relaxed);
    WAIT.fetch_add(wait, Relaxed);
    MAX_WAIT.fetch_max(wait, Relaxed);
    HOLD.fetch_add(end.saturating_sub(entered), Relaxed);
    result
}

/// Cumulative counts on the existing RUNTIME_IDS status row, outside the shared digest.
pub(super) fn status(row: &mut Row<'_>) {
    if ENABLED.load(Acquire) != 0 {
        row.u64("ui_locks", CALLS.load(Relaxed));
        row.u64("ui_wait_ns", WAIT.load(Relaxed));
        row.u64("ui_hold_ns", HOLD.load(Relaxed));
        row.u64("ui_max_wait_ns", MAX_WAIT.load(Relaxed));
        row.u64("ui_other", OTHER.load(Relaxed));
    }
}
