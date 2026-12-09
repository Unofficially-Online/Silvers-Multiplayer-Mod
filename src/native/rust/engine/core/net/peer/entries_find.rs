//! The ring of apply ticks: a tick's slot, found or taken over, and the moment its record set became complete.
use x4::os;

use super::c_api::clients;
use super::state::STATE;
use super::types::{RING, RING_SLOTS};

/// Every player's bit (C's peer_all: `(1 << wire_clients) - 1` in u32).
pub fn all_mask() -> u32 {
    1u32.wrapping_shl(clients()).wrapping_sub(1)
}

/// QueryPerformanceCounter in microseconds (C's peer_now_us; 0 without a frequency): statistics only.
pub fn now_us() -> i64 {
    let count = os::performance_counter();
    let frequency = os::performance_frequency();
    if frequency <= 0 {
        return 0;
    }
    count / frequency * 1_000_000 + count % frequency * 1_000_000 / frequency
}

/// The ring slot of `tick` when it holds that tick; else, with `create`, the slot taken over for it (tick, used,
/// flags and times reset, the blobs left as they were: `have` says which are valid); else None (C's peer_entry_at).
pub fn find_entry(tick: u64, create: bool) -> Option<usize> {
    let slot = (tick % u64::from(RING)) as usize;
    STATE.entries.with_mut(|entries| {
        let e = &mut entries[slot];
        if e.used != 0 && e.tick == tick {
            return Some(slot);
        }
        if !create {
            return None;
        }
        e.tick = tick;
        e.used = 1;
        e.have = 0;
        e.is_final = 0;
        e.ran = 0;
        e.complete_us = 0;
        e.permit_us = 0;
        Some(slot)
    })
}

/// Stamps the moment the slot's record set became complete, once, before its permit (C's peer_complete).
pub fn mark_complete(slot: usize) {
    debug_assert!(slot < RING_SLOTS);
    let all = all_mask();
    let due = STATE.entries.with_mut(|entries| {
        let e = &entries[slot];
        e.complete_us == 0 && e.is_final == 0 && e.have == all
    });
    if due {
        let now = now_us();
        STATE.entries.with_mut(|entries| entries[slot].complete_us = now);
    }
}
