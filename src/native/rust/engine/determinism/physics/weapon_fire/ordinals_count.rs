//! A weapon's call ordinal in the tick and the frame's keyed shots (C's wfire_ordinal, wfire_frame_note).
use x4::{gate, lockstep};

use super::state::STATE;
use super::types::*;

/// The weapon's call ordinal in this tick, from 1; 0 when no slot was free within the probes (C's wfire_ordinal).
pub fn ordinal_count(key: u64) -> u64 {
    let mask = ORDINALS as u32 - 1;
    let mut h = (lockstep::mix(key) as u32) & mask;
    for _ in 0..PROBES {
        let entry = &STATE.ordinals[h as usize];
        if entry.tick.get() != gate::tick() || entry.key.get() == 0 {
            entry.key.set(key);
            entry.tick.set(gate::tick());
            entry.count.set(1);
            return 1;
        }
        if entry.key.get() == key {
            entry.count.bump();
            return entry.count.get();
        }
        h = (h + 1) & mask;
    }
    STATE.table_full.bump();
    0
}

/// One keyed shot counted; the frame's first ones kept with the weapon's key and the shot index (C's
/// wfire_frame_note).
pub fn shot_count(key: u64, shot: u64) {
    STATE.keyed.bump();
    STATE.frame_keyed.bump();
    let n = STATE.frame_keyed.get();
    if n <= FRAME_SHOTS as u64 {
        let entry = &STATE.frame_shots[n as usize - 1];
        entry.key.set(key);
        entry.shot.set(shot);
    }
}
