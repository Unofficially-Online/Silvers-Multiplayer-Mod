//! The simulation's boost and travel by tick: the HUD's answers, forward-filled over ticks it did not ask.
use super::state::STATE;
use super::types::{Level, RING};

/// Notes the simulation's level of channel `ch` at `tick` (othr_level_note).
pub fn note(ch: usize, tick: u64, state: u8) {
    STATE.model.levels.set_at2(ch, (tick % RING as u64) as usize, Level { tick, state, valid: 1 });
}

/// The level of channel `ch` at `tick` or the last noted before it, within half the ring (othr_level_at).
pub fn at(ch: usize, tick: u64) -> Option<u8> {
    let mut back = 0u64;
    while back < (RING / 2) as u64 && back <= tick {
        let l = entry(ch, tick - back);
        if l.valid != 0 && l.tick == tick - back {
            return Some(l.state);
        }
        back += 1;
    }
    None
}

/// The level entry of channel `ch` at ring position `tick % RING`, as noted.
pub fn entry(ch: usize, tick: u64) -> Level {
    STATE.model.levels.at2(ch, (tick % RING as u64) as usize)
}
