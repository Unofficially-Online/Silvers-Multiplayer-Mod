//! An authentic record of a peer, held for its apply tick T = tick + 1 + k: once per slot; an identical copy is a
//! duplicate, a different one stops (104 after the permit, 108 before).
use x4::net::tick_count_ms;

use super::c_api::{nat_is_traversal, traversal_alive, window_k};
use super::entries_find::{find_entry, mark_complete};
use super::notices_write::write_notice;
use super::state::STATE;
use super::types::{RING, STOP_EQUIVOCATION, STOP_MISMATCH};

/// Counts a dropped datagram: 0 (C's peer_drop).
pub fn drop_datagram() -> u32 {
    STATE.dropped.bump();
    0
}

/// Holds `blob` as slot's record of `tick` (C's peer_accept): 0, or the stop reason after the fail notice went
/// to the relay. Too far ahead or past u64 is dropped; a tick already final and gone is counted stale.
pub fn latch_record(slot: u32, tick: u64, blob: &[u8]) -> u32 {
    let k = window_k();
    if tick > u64::MAX - 1 - u64::from(k) {
        return drop_datagram();
    }
    let apply = tick + 1 + u64::from(k);
    let final_tick = STATE.final_tick.get();
    let at = if apply <= final_tick {
        let Some(at) = find_entry(apply, false) else {
            STATE.stale.bump();
            return 0;
        };
        at
    } else if apply - final_tick >= u64::from(RING) {
        return drop_datagram();
    } else {
        find_entry(apply, true).expect("a created entry")
    };
    let bit = 1u32 << (slot - 1);
    let held = STATE.entries.with_mut(|entries| {
        let e = &mut entries[at];
        if e.have & bit == 0 {
            return None;
        }
        let row = &e.blobs[(slot - 1) as usize];
        let length = row.iter().position(|&b| b == 0).unwrap_or(row.len());
        Some((&row[..length] == blob, e.is_final != 0))
    });
    if let Some((same, is_final)) = held {
        if same {
            STATE.duplicates.bump();
            return 0;
        }
        let reason = if is_final { STOP_MISMATCH } else { STOP_EQUIVOCATION };
        write_notice(reason);
        return reason;
    }
    STATE.entries.with_mut(|entries| {
        let e = &mut entries[at];
        let row = &mut e.blobs[(slot - 1) as usize];
        row[..blob.len()].copy_from_slice(blob);
        row[blob.len()] = 0;
        e.have |= bit;
    });
    STATE.received.bump();
    mark_complete(at);
    if nat_is_traversal() {
        traversal_alive(slot, tick_count_ms()); // the direct path carries
    }
    0
}
