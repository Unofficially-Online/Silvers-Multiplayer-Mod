//! The EVENT_RNG status row and the delivery rows.
use x4::{Ordering, Row, gate};

use super::state::STATE;
use super::types::{RING, UNKNOWN_DRAWS};

/// The class names of a row's key (world identity's saved, created, none).
const CLASSES: [&str; 3] = ["saved", "created", "none"];
/// The mode names of the status row.
const MODES: [&str; 3] = ["off", "observe", "key"];

/// One delivery row by absolute index into `row` (C's event_rng_row): 0 when there is none or it is being
/// written; an evicted row says evicted=1.
pub fn row_write(index: u64, row: &mut Row<'_>) -> i32 {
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
    let r = &ring.rows()[(index % RING as u64) as usize];
    if r.ready.load(Ordering::SeqCst) != index as i64 {
        return 0;
    }
    let mut draws = [0u8; 16];
    let draws_length = {
        let mut text = Row::begin(&mut draws);
        if r.draws.get() == UNKNOWN_DRAWS {
            text.append_text("-1");
        } else {
            text.append_uint(r.draws.get());
        }
        text.len()
    };
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    let key_class = r.key_class.get();
    row.text("class", CLASSES[if key_class < 3 { key_class as usize } else { 2 }]);
    row.hex64("key", r.key.get());
    row.hex("stype", r.source_type.get());
    row.hex("etype", r.event_type.get());
    row.hex64("due", r.due.get());
    row.hex64("entry", r.entry.get());
    row.chars("draws", &draws[..draws_length]);
    row.uint("keyed", u32::from(r.keyed.get()));
    row.end()
}

/// The EVENT_RNG status row (C's event_rng_status).
pub fn status_write(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let mode = STATE.mode.get().value();
    row.int("armed", STATE.armed.load(Ordering::SeqCst));
    row.text("mode", MODES[if (0..3).contains(&mode) { mode as usize } else { 0 }]);
    row.u64("frame", gate::tick());
    row.u64("calls", counts.calls.get());
    row.u64("keyed", counts.keyed.get());
    row.u64("local", counts.local.get());
    row.u64("drawn", counts.drawn.get());
    row.u64("draws", counts.draws.get());
    row.u64("unknown", counts.unknown.get());
    row.u64("trade", counts.trade.get());
    row.u64("trade_drawn", counts.trade_drawn.get());
    row.u64("trade_draws", counts.trade_draws.get());
    row.u64("boot", counts.boot.get());
    row.u64("boot_keyed", counts.boot_keyed.get());
    row.u64("unreadable", counts.unreadable.get());
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.i64("unwound", STATE.unwound.load(Ordering::SeqCst));
    row.uint("max_depth", STATE.max_depth.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.hex64("keyset", counts.keyset.get());
    row.hex64("drawset", counts.drawset.get());
    row.key("window");
    row.append_u64(STATE.window_from.get());
    row.append_text("-");
    row.append_u64(STATE.window_to.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.ctext("stage", STATE.stage.get());
}
