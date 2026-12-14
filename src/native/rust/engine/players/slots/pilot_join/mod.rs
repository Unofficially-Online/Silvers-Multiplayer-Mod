//! Pilot join: a joiner resumes the pilot slots of a running session from the session's state at the save.
//! X4 saves and loads one player only, so players 2..N, their seats, the slot tables and their controllers' values
//! travel in the join package (pilot_players, pilot_state); the joiner rebuilds them at T+1.
//! Turn on: native_gate_join_in_window = true on the joiner; the play launcher sets it in every game with open join
//! slots. Limits: one park pending at a time; a rebuild that cannot match refuses and says why.
//! History: docs/native/history/pilot_join.md
mod c_api;
mod lua_export;
mod park_arm;
mod players_decode;
mod players_encode;
mod pointers_encode;
mod resume_apply;
mod slots_apply;
mod state;
mod status_write;
mod tables_decode;
mod tables_encode;
mod types;
mod words_apply;
mod words_read;

use x4::Row;

/// C's `n + snprintf(out + n, capacity - n, ...)`: one snprintf call written by `part` at byte `n` of `out`,
/// cut at the end and 0-ended as snprintf, answering n plus the full length (callers keep 0 <= n <= capacity).
pub fn text_write(out: &mut [u8], n: i32, part: impl FnOnce(&mut Row<'_>)) -> i32 {
    let at = usize::try_from(n).expect("pilot join text: a negative position");
    let mut row = Row::begin(&mut out[at..]);
    part(&mut row);
    n + row.length()
}

/// The little-endian u64 at word `index` of a table of C's u64 bytes (C's `table[index]` on this target).
pub fn word_get(bytes: &[u8], index: usize) -> u64 {
    let at = index * 8;
    u64::from_le_bytes(bytes[at..at + 8].try_into().expect("8 bytes"))
}

/// Store `value` at word `index` of a table of C's u64 bytes.
pub fn word_set(bytes: &mut [u8], index: usize, value: u64) {
    let at = index * 8;
    bytes[at..at + 8].copy_from_slice(&value.to_le_bytes());
}
