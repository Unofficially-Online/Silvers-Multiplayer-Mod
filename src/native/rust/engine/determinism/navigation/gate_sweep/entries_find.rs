//! The record of a gate and ship pair (C's gsw_find), under the lock.
use super::types::Entry;

/// The pair's record; with `make`, a free one (else the oldest not pending) is cleared and given to the pair.
pub fn find(entries: &mut [Entry], gate_id: u64, ship_id: u64, tick: u64, make: bool) -> Option<usize> {
    let mut free_one: Option<usize> = None;
    let mut oldest: Option<usize> = None;
    for (i, e) in entries.iter().enumerate() {
        if e.used != 0 && e.gate_id == gate_id && e.ship_id == ship_id {
            return Some(i);
        }
        if e.used == 0 {
            if free_one.is_none() {
                free_one = Some(i);
            }
        } else if e.pending == 0 && oldest.is_none_or(|o| e.tick < entries[o].tick) {
            oldest = Some(i);
        }
    }
    if !make {
        return None;
    }
    let k = free_one.or(oldest)?;
    entries[k] = Entry { used: 1, gate_id, ship_id, tick, ..Entry::EMPTY };
    Some(k)
}
