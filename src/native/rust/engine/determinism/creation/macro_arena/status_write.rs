//! The MACRO_ARENA status row and the ring's rows.
use x4::c::c_int;
use x4::{Ordering, Row, gate};

use super::state::STATE;
use super::types::{KIND_NAMES, RING};

/// Ring row `index` into a begun row: 0 when there is no ring, the row is not written yet or is being
/// rewritten; an evicted row says so (C's ma_row).
pub fn row_write(index: u64, row: &mut Row<'_>) -> c_int {
    let count = STATE.rows.load(Ordering::SeqCst);
    let Some(ring) = STATE.ring.get() else {
        return 0;
    };
    if index as i64 >= count {
        return 0;
    }
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let written = &ring.rows()[(index % RING as u64) as usize];
    if written.ready.load(Ordering::SeqCst) != index as i64 {
        return 0;
    }
    let kind = usize::from(written.kind.get());
    row.u64("index", index);
    row.u64("tick", written.tick.get());
    row.text("kind", KIND_NAMES[if kind < KIND_NAMES.len() { kind } else { 0 }]);
    row.hex64("id", written.id.get());
    row.hex_digits("slot", written.slot.get(), 8);
    row.hex64("other", written.other.get());
    row.end()
}

/// The MACRO_ARENA status row (C's ma_status).
pub fn status_write(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let audit = &STATE.audit;
    row.int("installed", STATE.installed.get());
    row.hex_u64("base", STATE.base.get().value() as u64);
    row.u64("frame", gate::tick());
    row.u64("created", counts.created.get());
    row.u64("live", counts.live.get());
    row.u64("freed", counts.freed.get());
    row.u64("unique", counts.unique.get());
    row.u64("ui", counts.ui.get());
    row.u64("fallback", counts.fallback.get());
    row.u64("collisions", counts.collisions.get());
    row.u64("duplicates", counts.duplicates.get());
    row.u64("db", audit.db.get());
    row.u64("outside", audit.outside.get());
    row.u64("misplaced", audit.misplaced.get());
    row.u64("probed", audit.probed.get());
    row.u64("audits", audit.audits.get());
    row.u64("partial", audit.partial.get());
    row.u64("bad_free", counts.bad_free.get());
    row.int("free_kept", STATE.free_kept.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
