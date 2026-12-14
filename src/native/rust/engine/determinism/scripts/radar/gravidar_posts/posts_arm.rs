//! Arming before the first admitted frame, and the stop.
use core::sync::atomic::Ordering;

use x4::gate;

use super::state::STATE;

/// Before the first admitted frame, on the UI thread, with the keyed unit apply armed.
pub fn arm(keyed: bool) -> bool {
    if STATE.armed.is_set() {
        return gate::active();
    }
    if !keyed
        || !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    STATE.rows.store(0, Ordering::SeqCst);
    for counter in [
        &STATE.posts,
        &STATE.changes,
        &STATE.timers,
        &STATE.dropped,
        &STATE.unmapped,
        &STATE.failures,
        &STATE.oversize,
        &STATE.digest,
        &STATE.tick_rows,
        &STATE.homeless,
        &STATE.absent,
    ] {
        counter.set(0);
    }
    STATE.tick.set(u64::MAX);
    STATE.armed.set(true);
    STATE.active.swap(1, Ordering::SeqCst);
    true
}

/// At the stop.
pub fn restore() {
    STATE.active.swap(0, Ordering::SeqCst);
}
