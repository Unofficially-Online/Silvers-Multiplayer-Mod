//! The per-tick ordinal of (owner, stream, start): its count of restores in this tick, in save order.
use super::c_api::mix;
use super::state::STATE;
use super::types::{PROBES, TABLE};

/// The restores of (owner, stream, start) in `tick` so far, this one included; 0 when the bounded table has no
/// slot for it (C's ai_wait_ordinal). A new tick clears only the previous tick's claimed slots.
pub fn ordinal_count(tick: u64, owner: u64, stream: u64, start: u64) -> u64 {
    if STATE.slots_tick.get() != tick {
        slots_clear();
        STATE.used_count.set(0);
        STATE.slots_tick.set(tick);
    }
    let first = (mix(owner ^ mix(stream ^ mix(start))) & (TABLE as u64 - 1)) as usize;
    for n in 0..PROBES {
        let index = (first + n) & (TABLE - 1);
        let slot = &STATE.slots[index];
        if slot.used.get() == 0 {
            slot.used.set(1);
            slot.tick.set(tick);
            slot.owner.set(owner);
            slot.stream.set(stream);
            slot.start.set(start);
            slot.count.set(1);
            let used = STATE.used_count.get();
            if (used as usize) < TABLE {
                STATE.used_index.set_at(used as usize, index as u32);
                STATE.used_count.set(used + 1);
            }
            return 1;
        }
        if slot.owner.get() == owner && slot.stream.get() == stream && slot.start.get() == start {
            let count = slot.count.get().wrapping_add(1);
            slot.count.set(count);
            return u64::from(count);
        }
    }
    0
}

/// Zero every slot the previous tick claimed (C's memset of each).
fn slots_clear() {
    let used = STATE.used_count.get() as usize;
    for i in 0..used.min(TABLE) {
        let slot = &STATE.slots[STATE.used_index.at(i) as usize];
        slot.tick.set(0);
        slot.owner.set(0);
        slot.stream.set(0);
        slot.start.set(0);
        slot.count.set(0);
        slot.used.set(0);
    }
}
