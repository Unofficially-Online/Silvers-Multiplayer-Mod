//! The diagnostic rows: MOVE_RNG_ROW per Move that drew, BODY_CLOCK_ROW per answer or play, each in its ring.
use x4::c::Opaque;
use x4::{Component, Ordering, gate};

use super::c_api;
use super::state::STATE;
use super::types::{CLOCK_ROWS, ClockRow, MOVE_ROWS, MoveRow};

/// Write one Move's row with its parent's portable ID (C's row block in mrng_run's __finally).
pub fn move_row_log(object: Opaque, id: u64, draws: u32, site: u32) {
    let moves = &STATE.moves;
    let mut parent_id = 0;
    let mut parent_class = 0;
    if let Some(parent_runtime) =
        c_api::component_of(object).and_then(Component::parent).and_then(Component::runtime_id)
        && parent_runtime != 0
    {
        parent_id = c_api::world_identity_key(parent_runtime, &mut parent_class);
    }
    let index = moves.row_cursor.fetch_add(1, Ordering::SeqCst);
    if let Some(ring) = moves.ring.get() {
        let row = MoveRow { tick: gate::tick(), id, parent: parent_id, draws, site };
        ring.set_at((index as u64 % MOVE_ROWS as u64) as usize, row);
    }
}

/// Write one clock row for `npc` (C's bclk_note_for): only with the ring, a body and the rows on.
pub fn clock_row_log(npc: u64, which: u32, motion: u64, value: u64) {
    let clock = &STATE.clock;
    let Some(ring) = clock.ring.get() else {
        return;
    };
    if npc == 0 || clock.rows_on.load(Ordering::SeqCst) == 0 {
        return;
    }
    let index = clock.cursor.fetch_add(1, Ordering::SeqCst);
    let row = ClockRow { tick: gate::tick(), id: npc, value, motion: motion as u32, which };
    ring.set_at((index as u64 % CLOCK_ROWS as u64) as usize, row);
}

/// Write one clock row for the body whose Move runs on this thread, if one runs (C's bclk_note).
pub fn clock_note_log(which: u32, motion: u64, value: u64) {
    if c_api::inside() != 0 {
        clock_row_log(c_api::body_npc(), which, motion, value);
    }
}
