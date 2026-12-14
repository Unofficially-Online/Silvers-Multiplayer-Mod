//! The joiner: the value a <ref> reader just built from the text takes its note's bits (the hook, the load).
use x4::Address;

use super::c_api::notes_received;
use super::notes_find::find_note;
use super::state::{STATE, count_up};
use super::types::{AHEAD, POSITION_BYTES, ROTATION_BYTES, value_bytes};

/// Gives the value at `out` its note's bits when a note of `kind` fits within AHEAD; the place stays otherwise
/// (C's join_sref_take).
pub fn apply_note(kind: u32, out: Address) {
    let index = kind.wrapping_sub(1) as usize;
    let bytes = value_bytes(kind);
    let mut mine = [0u8; ROTATION_BYTES];
    count_up(&STATE.read, index);
    if out.is_null() || !out.read_into(&mut mine[..bytes]) {
        STATE.apart.set(STATE.apart.get().wrapping_add(1));
        return;
    }
    let count = STATE.received_count.get();
    let mut places = STATE.received_at.get();
    let search = find_note(notes_received(), count, kind, places[index], &mine[..bytes]);
    if search.at >= count || search.tried >= AHEAD {
        if search.tried != 0 {
            STATE.apart.set(STATE.apart.get().wrapping_add(1));
        } else {
            STATE.short.set(STATE.short.get().wrapping_add(1));
        }
        return;
    }
    STATE.skipped.set(STATE.skipped.get().wrapping_add(u64::from(search.tried)));
    places[index] = search.at + 1;
    STATE.received_at.set(places);
    let note = notes_received()[search.at as usize].value;
    if mine[..bytes] != note[..bytes] {
        write_value(out, &note, bytes);
        count_up(&STATE.set, index);
    }
}

/// The note's first `bytes` bytes stored over X4's value (C's memcpy).
fn write_value(out: Address, note: &[u8; ROTATION_BYTES], bytes: usize) {
    if bytes == ROTATION_BYTES {
        out.store_plain(*note);
    } else {
        let mut position = [0u8; POSITION_BYTES];
        position.copy_from_slice(&note[..POSITION_BYTES]);
        out.store_plain(position);
    }
}
