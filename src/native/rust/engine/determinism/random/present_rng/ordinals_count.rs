//! An effect call's ordinal among the tick's calls of its (site, owner): part of its word.
use x4::gate;

use super::state::STATE;
use super::types::{EFFECT_KEYS, OVERFLOW_ORDINAL};

/// The call's ordinal among the tick's calls of (site, owner), from 0; the overflow bit with the pair count when
/// the table is full (C's prng_effect_ordinal).
pub fn ordinal_count(site: u32, owner: u64) -> u32 {
    let tick = gate::tick();
    if STATE.effect_tick.get() != tick {
        STATE.effect_tick.set(tick);
        STATE.effect_key_count.set(0);
    }
    let count = STATE.effect_key_count.get();
    for key in &STATE.effect_keys[..count as usize] {
        if key.site.get() == site && key.owner.get() == owner {
            let ordinal = key.count.get();
            key.count.set(ordinal.wrapping_add(1));
            return ordinal;
        }
    }
    if count as usize == EFFECT_KEYS {
        STATE.effect_overflow.set(STATE.effect_overflow.get().wrapping_add(1));
        return OVERFLOW_ORDINAL | count;
    }
    let key = &STATE.effect_keys[count as usize];
    key.site.set(site);
    key.owner.set(owner);
    key.count.set(1);
    STATE.effect_key_count.set(count + 1);
    0
}
