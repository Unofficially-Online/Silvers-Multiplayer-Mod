//! The window from the radar pass's publish to the pathing join: a hook's way in and out, the failure count, the
//! open (a new, empty side table) and the close (waits for the hooks inside to leave).
use x4::Ordering;

use super::c_api;
use super::state::STATE;

/// Spins of `pause` before the close yields its time slice instead.
const SPINS_BEFORE_YIELD: u32 = 4096;

/// A hook's way in: true inside an open window, counted so the close waits for it to leave (C's gshadow_enter).
pub fn enter() -> bool {
    // C's volatile read, then the Interlocked recheck after the count.
    if STATE.open.load(Ordering::Relaxed) == 0 {
        return false;
    }
    STATE.active.fetch_add(1, Ordering::SeqCst);
    if STATE.open.load(Ordering::SeqCst) != 0 {
        return true;
    }
    STATE.active.fetch_sub(1, Ordering::SeqCst);
    false
}

/// A hook's way out (C's gshadow_leave).
pub fn leave() {
    STATE.active.fetch_sub(1, Ordering::SeqCst);
}

/// A copy that could not be made: this module's and the Gravidar's failure counts (C's gshadow_fail; stop 62).
pub fn fail() {
    STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
    c_api::gravidar_failure_count();
}

/// At the publish, the Gravidar thread held at Run's first lock: a new, empty table, then the window open
/// (C's gshadow_window_open; the table's restart is one kept C expression, as C's lock block).
pub fn open() {
    if !STATE.installed.is_set() {
        return;
    }
    c_api::marking_set(0);
    // Under the kept table's lock: the next generation (never 0), the chunks reused from the first, sizes 0.
    c_api::table_restart();
    STATE.counts.windows.set(STATE.counts.windows.get() + 1);
    STATE.open.swap(1, Ordering::SeqCst);
}

/// At the pathing join: no reader is left; the hooks pass through once those inside have left
/// (C's gshadow_window_close).
pub fn close() {
    if STATE.open.load(Ordering::Relaxed) == 0 {
        return;
    }
    // Before the close: a write after it is marked for the verify.
    c_api::marking_set(1);
    STATE.open.swap(0, Ordering::SeqCst);
    let mut spins: u32 = 0;
    while STATE.active.load(Ordering::SeqCst) != 0 {
        if spins < SPINS_BEFORE_YIELD {
            core::hint::spin_loop();
        } else {
            x4::thread::yield_now();
        }
        spins = spins.wrapping_add(1);
    }
}
