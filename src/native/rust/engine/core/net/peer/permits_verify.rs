//! The relay's permits against the held records: a tick may run on all N peer records at most m ticks past F
//! (the newest tick whose permit and every earlier one arrived); every permit still checks the records.
use super::c_api::{STOP_PERMIT_CONFLICT, clients, input_copy, window_k};
use super::entries_find::{all_mask, find_entry, now_us};
use super::notices_write::write_notice;
use super::state::STATE;
use super::types::{LINKS_ACTIVE, STOP_MISMATCH};
use super::window_set::is_on;

/// True when `tick` is more than m ticks past F, with links on (C's peer_holds).
pub fn holds(tick: u64) -> bool {
    is_on() && tick > STATE.final_tick.get().wrapping_add(STATE.window.get() as u64)
}

/// Runs `tick` on its N peer records without the relay's permit when allowed (C's peer_take): the records become
/// the gate's inputs; true when taken.
pub fn take(tick: u64) -> bool {
    let final_tick = STATE.final_tick.get();
    if STATE.links.get() != LINKS_ACTIVE || final_tick < 1 || holds(tick) || tick > STATE.last_tick.get() {
        return false;
    }
    let all = all_mask();
    let Some(at) = find_entry(tick, false) else {
        return false;
    };
    let entry = STATE.entries.with_mut(|entries| entries[at]);
    if entry.is_final != 0 || entry.have != all {
        return false;
    }
    for i in 0..clients() {
        input_copy(i, &entry.blobs[i as usize]);
    }
    STATE.entries.with_mut(|entries| entries[at].ran = 1);
    STATE.runs.bump();
    let behind = tick.wrapping_sub(final_tick);
    if behind > STATE.behind_max.get() {
        STATE.behind_max.set(behind);
    }
    true
}

/// The text of a 0-terminated row (C's string up to its 0).
fn text_of(row: &[u8]) -> &[u8] {
    &row[..row.iter().position(|&b| b == 0).unwrap_or(row.len())]
}

/// Checks the relay's permit of `tick` (every blob) against the held records (C's peer_permit): 1 ok; -3 another
/// copy of a final permit (103), -4 a held peer copy differs (104), each after the fail notice.
pub fn verify_permit(tick: u64, blobs: &[&[u8]]) -> i32 {
    if !is_on() {
        return 1;
    }
    let Some(at) = find_entry(tick, tick > STATE.final_tick.get()) else {
        return 1;
    };
    let entry = STATE.entries.with_mut(|entries| entries[at]);
    let n = clients() as usize;
    if entry.is_final != 0 {
        if (0..n).any(|i| text_of(&entry.blobs[i]) != blobs[i]) {
            write_notice(STOP_PERMIT_CONFLICT);
            return -3;
        }
        return 1;
    }
    if (0..n).any(|i| entry.have & (1u32 << i) != 0 && text_of(&entry.blobs[i]) != blobs[i]) {
        write_notice(STOP_MISMATCH);
        return -4;
    }
    let all = all_mask();
    let permit_us = now_us();
    STATE.entries.with_mut(|entries| {
        let e = &mut entries[at];
        for (row, blob) in e.blobs.iter_mut().zip(blobs.iter()).take(n) {
            row[..blob.len()].copy_from_slice(blob);
            row[blob.len()] = 0;
        }
        e.have = all;
        e.is_final = 1;
        e.permit_us = permit_us;
    });
    if entry.complete_us != 0 {
        STATE.first.bump();
        if permit_us > entry.complete_us {
            STATE.lead_us.set(STATE.lead_us.get().wrapping_add((permit_us - entry.complete_us) as u64));
        }
    } else {
        STATE.relay_first.bump();
    }
    while let Some(following) = find_entry(STATE.final_tick.get().wrapping_add(1), false) {
        if STATE.entries.with_mut(|entries| entries[following].is_final) == 0 {
            break;
        }
        STATE.final_tick.bump();
    }
    1
}

/// The first report to resend while waiting (C's peer_resend_from): from F-k when that is older than `from`.
pub fn resend_from(from: u64) -> u64 {
    if !is_on() {
        return from;
    }
    let final_tick = STATE.final_tick.get();
    let k = u64::from(window_k());
    let first = final_tick.saturating_sub(k);
    first.min(from)
}
