//! Arming: gate.border_census() on the UI thread once the script streams are armed.
use x4::{OwnTable, gate};

use super::c_api;
use super::state::STATE;

/// 1 when armed (also when it already was); false before the script streams are armed or off the UI thread.
pub fn arm() -> bool {
    if STATE.on.is_set() {
        return true;
    }
    if c_api::script_rng_armed() == 0 || !gate::on_frame_thread() {
        return false;
    }
    if STATE.table.get().is_none() {
        STATE.table.set(OwnTable::allocate());
    }
    if STATE.table.get().is_none() {
        return false;
    }
    STATE.first.set(gate::tick());
    c_api::watch(1);
    STATE.on.set(true);
    true
}
