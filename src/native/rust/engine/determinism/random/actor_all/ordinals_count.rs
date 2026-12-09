//! The per-tick ordinal of a (path, ID): its scopes so far this tick, on the simulation thread.
use x4::gate;

use super::c_api;
use super::state::STATE;
use super::types::{ORDINALS, PROBES};

/// The (path, ID)'s ordinal this tick, counting this call; 0 when the table is full.
pub fn ordinal_count(path: usize, id: u64) -> u64 {
    if STATE.epoch_tick.get() != gate::tick() {
        STATE.epoch_tick.set(gate::tick());
        STATE.epoch.bump();
        if STATE.epoch.get() == 0 {
            // C's memset of the table at the epoch's wrap.
            for slot in &STATE.slots {
                slot.id.set(0);
                slot.path.set(0);
                slot.count.set(0);
                slot.epoch.set(0);
            }
            STATE.epoch.set(1);
        }
    }
    let first = c_api::lockstep_mix(id ^ ((path as u64) << 59)) as u32 & (ORDINALS as u32 - 1);
    for n in 0..PROBES {
        let slot = &STATE.slots[(first.wrapping_add(n) & (ORDINALS as u32 - 1)) as usize];
        if slot.epoch.get() != STATE.epoch.get() {
            slot.epoch.set(STATE.epoch.get());
            slot.id.set(id);
            slot.path.set(path as u32);
            slot.count.set(1);
            return 1;
        }
        if slot.id.get() == id && slot.path.get() == path as u32 {
            slot.count.bump();
            return u64::from(slot.count.get());
        }
    }
    STATE.table_full.bump();
    0
}
