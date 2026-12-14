//! The per-tick ordinal of a listener's warps: an open-addressing table cleared at a new tick, half of it
//! probed.
use x4::{gate, lockstep};

use super::state::STATE;
use super::types::{ORDINALS, OrdinalSlot};

/// The object's warps so far in this tick (1 for the first), 0 when the table is full (C's wr_ordinal).
pub fn ordinal(key: u64) -> u32 {
    let tick = gate::tick();
    if STATE.tick.get() != tick {
        STATE.tick.set(tick);
        STATE.slots.fill(OrdinalSlot::ZERO);
    }
    let mut at = (lockstep::mix(key) & (ORDINALS as u64 - 1)) as usize;
    for _ in 0..ORDINALS / 2 {
        let mut slot = STATE.slots.at(at);
        if slot.key == key {
            slot.count = slot.count.wrapping_add(1);
            STATE.slots.set_at(at, slot);
            return slot.count;
        }
        if slot.key == 0 {
            STATE.slots.set_at(at, OrdinalSlot { key, count: 1, pad: [0; 4] });
            return 1;
        }
        at = (at + 1) & (ORDINALS - 1);
    }
    0
}
