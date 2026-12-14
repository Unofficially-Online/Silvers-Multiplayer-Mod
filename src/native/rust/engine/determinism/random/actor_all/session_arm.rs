//! Arming (before the load, after the boot installed the seeded agent and ship modules) and the scope rows' switch.
use x4::{Ordering, gate, os};

use super::c_api;
use super::frames_count::armed;
use super::state::STATE;

/// native_gate_actor_rng_all (C's actor_all_arm): a rerun answers whether the seeded modules still stand.
pub fn arm() -> bool {
    if STATE.armed.load(Ordering::SeqCst) != 0 {
        return gate::active()
            && c_api::agent_installed()
            && c_api::agent_seeded()
            && c_api::ship_installed()
            && c_api::ship_seeded();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || os::thread_id() != gate::frame_thread()
        || !c_api::world_identity_installed()
        || !c_api::agent_installed()
        || !c_api::agent_seeded()
        || !c_api::ship_installed()
        || !c_api::ship_seeded()
    {
        return false;
    }
    STATE.qpc0.set(os::performance_counter());
    STATE.tsc0.set(os::timestamp_counter());
    STATE.armed.swap(1, Ordering::SeqCst);
    true
}

/// gate.actor_rng_rows(): keep scope rows from now on; after arming, before the first admitted frame.
pub fn rows_arm() -> bool {
    let ok = armed() && gate::tick() == 0 && os::thread_id() == gate::frame_thread();
    if ok && STATE.rows_armed.load(Ordering::SeqCst) == 0 {
        // C's plain store of the volatile count, then the interlocked switch.
        STATE.rows.store(0, Ordering::Relaxed);
        STATE.rows_armed.swap(1, Ordering::SeqCst);
    }
    ok
}
