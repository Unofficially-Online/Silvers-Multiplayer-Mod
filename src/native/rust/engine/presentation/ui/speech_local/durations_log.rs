//! Duration changes (rows only): the frame compares every speak data of the set with what it saw the frame before;
//! a duration that changed under the same start gets a SPEECH_DUR row, which names a new writer.
use core::sync::atomic::Ordering;

use x4::data::{entity_speak_data as speak, speak_data_set_node as node, timer_base};
use x4::{Address, image};

use super::rows_write::{entry, row};
use super::speakers_find::speaker_owner;
use super::state::STATE;
use super::subtitles_filter::set_next;
use super::types::{DURS, ROW_DURATION, WALK_STEPS};

/// A SPEECH_DUR row: the voice handle, the old and new duration bits, the start and the clock now
/// (C: spl_change_row).
fn change_row(kind: u32, data: Address, old: u64, now_bits: u64, ui: i32) {
    let owner = speaker_owner(data);
    let at = row(kind, data, Address::new(0), owner, 0);
    let handle = data.offset(speak::VOICE_HANDLE).read::<u32>().unwrap_or(0);
    let start = data.offset(speak::LINE_START).read::<u64>().unwrap_or(0);
    let clock = image::read_global::<u64>(&timer_base::global::UNPAUSED_REAL_TIME).unwrap_or(0);
    let row = entry(at);
    row.all.set(handle);
    row.result.set(ui);
    row.first.set(old);
    row.chosen.set(now_bits);
    row.start.set(start);
    row.duration.set(clock);
}

/// The scan of the set from `begin` to `end` (C: spl_dur_scan).
pub fn scan(begin: Address, end: Address) {
    let mut at = begin;
    let mut steps = 0;
    while !at.is_null() && at != end && steps < WALK_STEPS {
        let data: Address = at.offset(node::proposed::VALUE).load_plain();
        if !data.is_null()
            && let Some(start) = data.offset(speak::LINE_START).read::<u64>()
            && let Some(duration) = data.offset(speak::DURATION).read::<u64>()
        {
            let p = data.value();
            let seen = &STATE.cuts.durations[((p >> 4) ^ (p >> 12)) % DURS];
            if seen.data.get() == data
                && seen.start.get() == start
                && seen.duration.get() != duration
                && duration != 0
            {
                STATE.cuts.duration_changes.fetch_add(1, Ordering::SeqCst);
                change_row(ROW_DURATION, data, seen.duration.get(), duration, 1);
            }
            seen.data.set(data);
            seen.start.set(start);
            seen.duration.set(duration);
        }
        at = set_next(at);
        steps += 1;
    }
}
