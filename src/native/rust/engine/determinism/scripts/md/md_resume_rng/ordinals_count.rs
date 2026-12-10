//! The per-tick ordinal of (owner, slot, activation): its count of draws in this tick, in load order.
use super::c_api::mix;
use super::state::STATE;
use super::types::{PROBES, TABLE};

/// The draws of (owner, slot, activation) in `tick`, this one included; 0: no slot (C's md_resume_ordinal).
pub fn ordinal_count(tick: u64, owner: u64, slot: u64, activation: u64) -> u64 {
    if STATE.slots_tick.get() != tick {
        for entry in &STATE.slots {
            entry.clear();
        }
        STATE.slots_tick.set(tick);
    }
    let first = (mix(owner ^ mix(slot ^ mix(activation))) & (TABLE as u64 - 1)) as usize;
    for n in 0..PROBES {
        let entry = &STATE.slots[(first + n) & (TABLE - 1)];
        if entry.used.get() == 0 {
            entry.used.set(1);
            entry.tick.set(tick);
            entry.owner.set(owner);
            entry.slot.set(slot);
            entry.activation.set(activation);
            entry.count.set(1);
            return 1;
        }
        if entry.owner.get() == owner && entry.slot.get() == slot && entry.activation.get() == activation {
            let count = entry.count.get().wrapping_add(1);
            entry.count.set(count);
            return u64::from(count);
        }
    }
    0
}
