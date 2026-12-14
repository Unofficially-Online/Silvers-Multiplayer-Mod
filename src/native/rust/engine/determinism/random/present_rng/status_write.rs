//! The PRESENT_RNG status row and the ring's row text.
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{ROWS, which};

/// Ring row `index` into `row` (begun by the caller, as C begins before its check): 0 when there is none; an
/// evicted row says evicted=1 (C's prng_row_text).
pub fn row_write(index: u64, row: &mut Row<'_>) -> i32 {
    let count = STATE.rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > ROWS as i64 && index < (count - ROWS as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &STATE.rows_ring[(index % ROWS as u64) as usize];
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex("site", r.site.get());
    row.hex64("owner", r.owner.get());
    row.uint("ordinal", r.ordinal.get());
    row.uint("shared", r.shared.get());
    row.uint("local", r.local.get());
    row.hex_u64("first_shared", r.first_shared.get());
    row.uint("kind", r.kind.get());
    row.uint("scope", r.scope.get());
    row.uint("swapped", r.swapped.get());
    row.hex_digits("found", r.found.get(), 8);
    row.uint("draws", r.draws.get());
    row.end()
}

/// One entry's calls/drew/draws after `key`.
fn entry_write(row: &mut Row<'_>, key: &str, entry: usize) {
    row.key(key);
    row.append_u64(STATE.calls.at(entry));
    row.append_text("/");
    row.append_u64(STATE.drew.at(entry));
    row.append_text("/");
    row.append_u64(STATE.draws.at(entry));
}

/// The PRESENT_RNG status row (C's prng_status).
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.uint("on", STATE.on.get());
    row.uint("swap", STATE.swap.get());
    entry_write(row, "effect", which::EFFECT);
    entry_write(row, "combat", which::COMBAT);
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
    row.u64("overflow", STATE.effect_overflow.get());
    row.key("ids");
    row.append_u64(STATE.ids_shared.get());
    row.append_text("/");
    row.append_u64(STATE.ids_local.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.i64("unpicked", STATE.unpicked.load(Ordering::SeqCst));
}
