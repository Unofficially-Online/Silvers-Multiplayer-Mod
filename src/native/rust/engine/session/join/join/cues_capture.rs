//! The saver's MD capture at T: every entry of the MD scheduler's heap (time, sequence, kind, cue) with its cue's
//! key into the MD records; void entries counted; the release and queued lists' lengths.
use x4::Address;
use x4::data::md_scheduler;

use super::c_api::{Engine, TablesOut, note, note_record, reader};
use super::contexts_capture::fail;
use super::cues_name::cue_key;
use super::types::MdRecord;

/// A heap entry's bytes (md_scheduler's schedule entry: time, sequence, kind, cue).
const ENTRY: usize = md_scheduler::proposed::SCHEDULE_ENTRY_SIZE as usize;

/// C's join_vector_count: the pointers in the vector at `at`; u32::MAX when unreadable or malformed.
fn vector_count(at: Address) -> u32 {
    let read = reader();
    let begin = read.read::<usize>(at);
    let end = if begin.is_some() { read.read::<usize>(at.offset(8)) } else { None };
    match (begin, end) {
        (Some(b), Some(e)) if e >= b => ((e - b) / 8) as u32,
        _ => u32::MAX,
    }
}

/// C's join_capture_md: the scheduler's heap entries with their cue keys into t's MD records, the MD sequence and
/// the counts in the GATE record. False with the site set (the heap unreadable, an entry, a cue key, memory).
pub fn capture_md(e: Engine, t: TablesOut) -> bool {
    let read = reader();
    let heap = e.scheduler().offset(md_scheduler::HEAP);
    let begin = read.read::<usize>(heap);
    let end = if begin.is_some() { read.read::<usize>(heap.offset(8)) } else { None };
    let bounds = match (begin, end) {
        (Some(b), Some(e)) if e >= b && (e - b) % ENTRY == 0 => Some((b, e)),
        _ => None,
    };
    let sequence = if bounds.is_some() { read.read::<u32>(e.md_sequence()) } else { None };
    let (Some((begin, end)), Some(sequence)) = (bounds, sequence) else {
        let (b, n) = (begin.unwrap_or(0), end.unwrap_or(0));
        note(|row| {
            row.append_text("check=md_heap,begin=").append_hex_u64(b as u64);
            row.append_text(",end=").append_hex_u64(n as u64);
        });
        return fail(20);
    };
    t.gate_md_seq_set(sequence);
    let mut cap: u32 = 0;
    for p in (begin..end).step_by(ENTRY) {
        let at = ((p - begin) / ENTRY) as u32;
        if !entry_take(e, t, p, at, &mut cap) {
            return false;
        }
    }
    t.gate_md_count_set(t.md_count());
    let scheduler = e.scheduler();
    t.gate_md_lists_set(
        vector_count(scheduler.offset(md_scheduler::RELEASE_LIST)),
        vector_count(scheduler.offset(md_scheduler::proposed::QUEUED_LIST)),
    );
    true
}

/// One heap entry at `p` (index `at`) into t's MD records (a void entry only counted); false with the site set.
fn entry_take(e: Engine, t: TablesOut, p: usize, at: u32, cap: &mut u32) -> bool {
    let Some(entry) = reader().read::<[u8; ENTRY]>(Address::new(p)) else {
        note(|row| {
            row.append_text("md#").append_uint(at).append_text(",check=entry,at=").append_hex_u64(p as u64);
        });
        return fail(21);
    };
    let mut r = MdRecord {
        time: u64::from_ne_bytes(entry[0..8].try_into().expect("8 bytes")),
        seq: u32::from_ne_bytes(entry[8..12].try_into().expect("4 bytes")),
        kind: u32::from_ne_bytes(entry[12..16].try_into().expect("4 bytes")),
        ..MdRecord::default()
    };
    let cue = usize::from_ne_bytes(entry[16..24].try_into().expect("8 bytes"));
    if cue == 0 {
        t.gate_md_void_bump();
        return true;
    }
    if !cue_key(e, cue, &mut r) {
        let (kind, seq, time) = (r.kind, r.seq, f64::from_bits(r.time));
        note_record(|row| {
            row.append_text("md#").append_uint(at).append_text(",kind=").append_uint(kind);
            row.append_text(",seq=").append_uint(seq).append_text(",time=");
            row.format_f64(c"%.17g", time).append_text(",cue=").append_hex_u64(cue as u64);
        });
        return fail(22);
    }
    if !t.md_push(cap, &r) {
        note(|row| {
            row.append_text("md#").append_uint(at).append_text(",check=memory");
        });
        return fail(23);
    }
    true
}
