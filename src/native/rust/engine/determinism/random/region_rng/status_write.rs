//! The REGION_RNG status row and the pass rows.
use x4::c::c_int;
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{RING, UNKNOWN_DRAWS};

/// The REGION_RNG row (C's region_rng_status).
pub fn status_write(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let cursor = counts.cursor.load(Ordering::SeqCst);
    let dropped = if cursor > RING as i64 { cursor - RING as i64 } else { 0 };
    let now = STATE.now.get();
    let last = STATE.last.get();
    row.int("armed", STATE.armed.get());
    row.int("installed", STATE.installed.get());
    row.int("active", STATE.active.load(Ordering::SeqCst));
    row.int("mode", STATE.mode.get());
    row.int("restored", STATE.restored.get());
    row.i64("calls", counts.calls.load(Ordering::SeqCst));
    row.i64("scoped", counts.scoped.load(Ordering::SeqCst));
    row.i64("keyed", counts.keyed.load(Ordering::SeqCst));
    row.i64("passed", counts.passed.load(Ordering::SeqCst));
    row.i64("threads", counts.threads.load(Ordering::SeqCst));
    row.i64("nested", counts.nested.load(Ordering::SeqCst));
    row.i64("unmapped", counts.unmapped.load(Ordering::SeqCst));
    row.i64("table_full", counts.table_full.load(Ordering::SeqCst));
    row.i64("fields", counts.fields_seen.load(Ordering::SeqCst));
    row.i64("field_overflow", counts.field_overflow.load(Ordering::SeqCst));
    row.i64("passes", counts.passes.load(Ordering::SeqCst));
    row.u64("draws", STATE.draws.get());
    row.i64("draws_unknown", counts.draws_unknown.load(Ordering::SeqCst));
    row.u64("cur_tick", now.tick);
    row.u64("cur_calls", now.calls);
    row.u64("cur_keyed", now.keyed);
    row.u64("cur_passes", now.passes);
    row.u64("cur_draws", now.draws);
    row.hex64("cur_keyset", now.keyset);
    row.hex64("cur_dueset", now.dueset);
    row.u64("last_tick", last.tick);
    row.u64("last_calls", last.calls);
    row.u64("last_keyed", last.keyed);
    row.u64("last_passes", last.passes);
    row.u64("last_draws", last.draws);
    row.hex64("last_keyset", last.keyset);
    row.hex64("last_dueset", last.dueset);
    row.i64("records", cursor);
    row.i64("dropped", dropped);
    row.uint("ring", RING as u32);
    row.i64("walks", counts.walks.load(Ordering::SeqCst));
    row.i64("memo_hits", counts.memo_hits.load(Ordering::SeqCst));
    row.i64("failures", counts.failures.load(Ordering::SeqCst));
    super::changed_fields::status(row);
}

/// The rows written so far when row `index` is one of them, else None: no row, and the out buffer untouched.
pub fn row_cursor(index: u64) -> Option<i64> {
    let cursor = STATE.counts.cursor.load(Ordering::SeqCst);
    if index as i64 >= cursor { None } else { Some(cursor) }
}

/// Pass row `index` (below `cursor`) into a begun row; an evicted row says so (C's region_rng_row after its
/// check). Times are exact double bits: last = this pass, due = next pass, prior = old due.
pub fn row_write(index: u64, cursor: i64, row: &mut Row<'_>) -> c_int {
    if cursor > RING as i64 && index < (cursor - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
    } else {
        let pass = STATE.ring.at((index % RING as u64) as usize);
        row.u64("index", index);
        row.u64("tick", pass.tick);
        row.hex64("region", pass.region);
        row.uint("field", pass.field);
        row.u64("ord", pass.ordinal);
        row.uint("mapped", u32::from(pass.mapped));
        row.uint("seeded", u32::from(pass.seeded));
        row.hex64("key", pass.key);
        row.hex64("word", pass.word);
        row.hex64("exit", pass.exit);
        row.i64("draws", if pass.draws == UNKNOWN_DRAWS { -1 } else { i64::from(pass.draws) });
        row.hex64("last", pass.last);
        row.hex64("due", pass.due);
        row.hex64("prior", pass.prior);
    }
    row.end()
}
