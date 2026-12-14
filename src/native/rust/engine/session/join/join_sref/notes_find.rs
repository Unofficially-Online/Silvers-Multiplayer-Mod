//! The joiner: the package's note a value the text gave was written from.
use super::types::{AHEAD, KIND_ROTATION, SrefRecord};

/// Is `mine` (the value the text gave) the one `note` was written from? Lanes 0-2 of each row, a rotation within
/// 1e-3, a position within 0.2 mm and 1e-5 of the coordinate; a NaN on either side never fits (C's join_sref_fits).
pub fn verify_fit(kind: u32, mine: &[u8], note: &[u8]) -> bool {
    let rows = if kind == KIND_ROTATION { 3 } else { 1 };
    for row in 0..rows {
        for lane in 0..3 {
            let at = 16 * row + 4 * lane;
            let a = lane_at(mine, at);
            let b = lane_at(note, at);
            let bound = if kind == KIND_ROTATION { 1e-3f32 } else { 2e-4f32 + 1e-5f32 * b.abs() };
            let within = (a - b).abs() <= bound;
            if !within {
                return false;
            }
        }
    }
    true
}

/// The float whose bytes start at `at` (C's memcpy into a float).
fn lane_at(bytes: &[u8], at: usize) -> f32 {
    f32::from_ne_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]])
}

/// Where the search for a fitting note ended: the place, and the notes of this kind that did not fit.
pub struct Search {
    /// The fitting note's place, or where the search stopped.
    pub at: u32,
    /// Notes of the kind tried and not fitting.
    pub tried: u32,
}

/// The first note of `kind` from `start` that `mine` fits, trying at most AHEAD of that kind (C's loop in
/// join_sref_take); notes of the other kind are passed without counting.
pub fn find_note(notes: &[SrefRecord], count: u32, kind: u32, start: u32, mine: &[u8]) -> Search {
    let mut at = start;
    let mut tried = 0;
    while at < count && tried < AHEAD {
        let note = &notes[at as usize];
        if note.kind == kind {
            if verify_fit(kind, mine, &note.value) {
                break;
            }
            tried += 1;
        }
        at += 1;
    }
    Search { at, tried }
}
