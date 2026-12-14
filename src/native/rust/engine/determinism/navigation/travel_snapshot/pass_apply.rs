//! MoveWorker's release and join, including the first snapshot and the first change to the leader read.
use x4::{Address, os};

use super::jobs_count::{drain, elapsed_us};
use super::state::STATE;
use super::types::WAIT_MS;
use super::{c_api, sites_install};

/// Publish only a complete walk, with its tick and frame count last.
pub fn take(manager: Address) -> bool {
    let start = os::performance_counter();
    let mut counters = [0; 6];
    if manager.is_null() || !c_api::collect(manager, &mut counters) {
        c_api::set_stage(c"snapshot");
        return false;
    }
    let end = os::performance_counter();
    STATE.snapshot.record(elapsed_us(start, end));
    let [agents, flagged, fresh, hash, unmapped, unmapped_flagged] = counters;
    STATE.agents.set(agents);
    STATE.flagged.set(flagged);
    STATE.fresh.set(fresh);
    STATE.hash.set(hash);
    STATE.unmapped.set(unmapped);
    STATE.unmapped_flagged.set(unmapped_flagged);
    STATE.created.set(c_api::walk_created.get());
    c_api::tick.set(c_api::stats_issued());
    c_api::add_frame();
    true
}

/// Copy the flags only while the last pass is idle, then record this release's job baseline.
pub fn before_release(manager: Address) -> bool {
    if c_api::read_installed.get() != 0 && c_api::idle.get() == 0 {
        c_api::set_stage(c"not_idle");
        return false;
    }
    if c_api::idle.get() != 0 && !take(manager) {
        return false;
    }
    c_api::idle.set(0);
    c_api::released.set(1);
    STATE.jobs.set(c_api::started() as u64);
    STATE.release_qpc.set(os::performance_counter());
    c_api::set_stage(c"released");
    true
}

/// Drain splices after the serial join and move the leader read once the first snapshot exists.
pub fn after_join(manager: Address) -> bool {
    let joined = os::performance_counter();
    if c_api::released.get() == 0 {
        c_api::set_stage(c"not_released");
        return false;
    }
    let Some(waited) = drain(WAIT_MS) else {
        return false;
    };
    STATE.pass.record(elapsed_us(STATE.release_qpc.get(), joined));
    STATE.wait.record(waited);
    STATE.jobs.set((c_api::started() as u64).wrapping_sub(STATE.jobs.get()));
    c_api::released.set(0);
    if c_api::read_installed.get() == 0 {
        if !take(manager) {
            return false;
        }
        if !sites_install::move_read() {
            c_api::set_stage(c"read_patch");
            return false;
        }
        c_api::read_installed.set(1);
    }
    c_api::idle.set(1);
    c_api::set_stage(c"joined");
    true
}
