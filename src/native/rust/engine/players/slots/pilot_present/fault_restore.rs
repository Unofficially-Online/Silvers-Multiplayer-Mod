//! After a fault in a scope nothing presents any more: every byte back now, on this thread (pres_fault_stop).
use core::sync::atomic::Ordering::SeqCst;

use super::c_api;
use super::state::STATE;

/// Counts the fault, stops presenting with the fault's text as the reason, leaves the scope, unpauses and stops.
pub fn fault_stop() {
    STATE.counts.faults.fetch_add(1, SeqCst);
    c_api::stop_presenting(c_api::fault_text());
    c_api::scope_leave();
    STATE.lifecycle.paused.set(0);
    c_api::stop();
}
