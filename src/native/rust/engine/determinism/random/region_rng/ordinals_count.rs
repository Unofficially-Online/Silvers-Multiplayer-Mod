//! The per-tick ordinal of a region's Moves: a bounded open-addressing table whose slots of an older epoch are
//! empty, so a new tick costs one increment.
use super::c_api;
use super::state::STATE;
use super::types::{OrdinalSlot, PROBES, TABLE};

/// This Move's ordinal among the region's Moves of `tick` (1, 2, ..); 0 when the table has no slot (C's
/// region_rng_ordinal).
pub fn ordinal(tick: u64, saved: u64) -> u64 {
    if STATE.epoch_tick.get() != tick {
        STATE.epoch_tick.set(tick);
        STATE.epoch.set(STATE.epoch.get().wrapping_add(1));
        if STATE.epoch.get() == 0 {
            STATE.slots.fill(OrdinalSlot::ZERO);
            STATE.epoch.set(1);
        }
    }
    let first = (c_api::lockstep_mix(saved) & (TABLE as u64 - 1)) as usize;
    for n in 0..PROBES {
        let at = (first + n) & (TABLE - 1);
        let mut slot = STATE.slots.at(at);
        if slot.epoch != STATE.epoch.get() {
            STATE.slots.set_at(at, OrdinalSlot { saved, count: 1, epoch: STATE.epoch.get() });
            return 1;
        }
        if slot.saved == saved {
            slot.count = slot.count.wrapping_add(1);
            STATE.slots.set_at(at, slot);
            return u64::from(slot.count);
        }
    }
    0
}
