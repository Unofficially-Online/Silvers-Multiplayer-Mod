//! The arming's reset and a new pass (C's qc_reset, qc_new_pass).
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use super::state::STATE;
use super::types::mode;

/// Everything back to its start, at the region camera's first arming (C's qc_reset; the chained counter
/// assignment stores right to left, as C evaluates it).
pub fn arm_reset() {
    STATE.mode.set(mode::OFF);
    STATE.fault.store(0, Relaxed);
    STATE.epoch.store(0, Relaxed);
    STATE.cache.clear();
    for counter in [
        &STATE.field_reads,
        &STATE.no_list,
        &STATE.no_room,
        &STATE.no_reader,
        &STATE.builds,
        &STATE.bad,
        &STATE.active_same,
        &STATE.active,
        &STATE.skipped,
        &STATE.quiet,
        &STATE.asked,
    ] {
        counter.store(0, Relaxed);
    }
    STATE.most_fields.store(0, Relaxed);
    STATE.most_regions.store(0, Relaxed);
    STATE.busy.store(0, Relaxed);
    STATE.contended.store(0, Relaxed);
}

/// A new pass of a store begins: the next entry reads the regions again (C's qc_new_pass; Interlocked).
pub fn pass_new() {
    STATE.epoch.fetch_add(1, SeqCst);
}
