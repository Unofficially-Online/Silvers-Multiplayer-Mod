//! The delivery rows: one per delivery that drew (or every delivery of the window's ticks), in a ring.
use x4::{Ordering, gate};

use super::identity_find::Identity;
use super::state::STATE;
use super::types::RING;

/// Write one delivery's row; `ready` is -1 while it is written and the row's index once it is (C's
/// event_rng_record). Any thread may write: the index is taken with an interlocked increment.
pub fn row_log(found: Identity, due: u64, entry: u64, draws: u32, keyed: bool) {
    let Some(ring) = STATE.ring.get() else {
        return;
    };
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &ring.rows()[(index as u64 % RING as u64) as usize];
    row.ready.swap(-1, Ordering::SeqCst);
    row.tick.set(gate::tick());
    row.key.set(found.key);
    row.due.set(due);
    row.entry.set(entry);
    row.source_type.set(found.source_type);
    row.event_type.set(found.event_type);
    row.draws.set(draws);
    row.key_class.set(found.key_class as u8);
    row.keyed.set(u8::from(keyed));
    row.ready.swap(index, Ordering::SeqCst);
}

/// The row window: every delivery of ticks [from, to] is a row; to = 0 turns it off. Before arming; a
/// configuration rerun while armed is accepted only with the same window (C's event_rng_window).
pub fn window_set(from: u64, to: u64) -> bool {
    if STATE.armed.load(Ordering::SeqCst) != 0 {
        return from == STATE.window_from.get() && to == STATE.window_to.get();
    }
    if to != 0 && (from < 1 || to < from || to - from > 600) {
        return false;
    }
    STATE.window_from.set(from);
    STATE.window_to.set(to);
    true
}
