//! Shape refresh around T. A body's compound holds its parts' poses as of its last shape refresh, due per shape
//! holder (determinism/physics/shape.h); the session's due times run on from long before T, the joiner's start at
//! its load. Every client forgets its fixture holders and the region camera's aligned objects at the boundary
//! after T+1 (native_gate_join_shape_refresh), so at step T+2 every holder refreshes from the same poses with the
//! keyed draw; the zones' mass traffic is made anew in that step. Crash note JOIN_SHAPE_RESET.
use x4::Row;

use super::c_api::{
    actor_capacity, crash_note, holder_set, rebuild_traffic_at, shape_holders_forget, shape_keys_forget,
    shape_records,
};
use super::state::STATE;

/// The crash-note row's buffer (C's char row[160]).
const RESET_ROW: usize = 160;

/// C's join_shape_forget: every fixture holder and the region camera's aligned objects forgotten; how many
/// holders were set.
pub fn forget() -> u32 {
    let mut held: u32 = 0;
    for actor in 0..actor_capacity() {
        for record in 0..shape_records() {
            if holder_set(actor, record) {
                held = held.wrapping_add(1);
            }
        }
    }
    shape_holders_forget();
    shape_keys_forget(); // every other body as well (reset)
    held
}

/// C's join_shape_reset: holders and aligned objects forgotten (every body's next refresh is a first one again,
/// so all refresh at step T+2), every zone's mass traffic made anew in the next step, one crash-note row.
pub fn reset(completed: u64) {
    let held = forget();
    STATE.shape_resets.set(STATE.shape_resets.get().wrapping_add(1));
    // determinism/attention/traffic_rows/restart.h: the traffic's members are in no save
    rebuild_traffic_at(completed.wrapping_add(1) as i64);
    let mut buffer = [0u8; RESET_ROW];
    let mut row = Row::begin(&mut buffer);
    row.append_text("[X4LAN] NATIVE_GATE JOIN_SHAPE_RESET tick=")
        .append_u64(completed)
        .append_text(" forgotten=")
        .append_uint(held)
        .append_text(" resets=")
        .append_uint(STATE.shape_resets.get())
        .append_text(" joiner=")
        .append_int(STATE.shape_joiner.get())
        .append_text("\r\n");
    let length = row.len();
    crash_note(&buffer, length);
}
