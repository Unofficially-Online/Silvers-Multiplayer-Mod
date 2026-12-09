//! The UI_EXPORTS status row (ux_status) and the census rows UI_EXPORT_ROW (ux_row_text).
use x4::state::CText;
use x4::{Ordering, Row};

use super::state::{STATE, count};
use super::types::{MODE_BLOCK, MODE_OBSERVE, RING, THREAD_NAMES};

/// Census row `index`: "index= tick= name= thread= blocked=", or "index= evicted=1" once the ring passed it; 0
/// not yet written (ux_row_text).
pub fn write_row(index: u64, row: &mut Row) -> i32 {
    let rows = count(&STATE.rows);
    if index as i64 >= rows {
        return 0;
    }
    if rows > RING as i64 && index < (rows - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let census = &STATE.ring[(index % RING as u64) as usize];
    if census.ready.load(Ordering::SeqCst) != index as i64 {
        return 0;
    }
    let export = census.index.get();
    let name = if export < STATE.count.get() { STATE.name.at(export as usize) } else { CText::of(c"?") };
    let thread = census.thread.get();
    row.u64("index", index);
    row.u64("tick", census.tick.get());
    row.ctext("name", name);
    row.text("thread", THREAD_NAMES[if thread < 3 { thread as usize } else { 2 }]);
    row.uint("blocked", u32::from(census.blocked.get()));
    row.end()
}

/// The mode's name in the row.
fn mode_name(mode: i32) -> &'static str {
    if mode == MODE_BLOCK {
        "block"
    } else if mode == MODE_OBSERVE {
        "observe"
    } else {
        "off"
    }
}

/// The UI_EXPORTS row (ux_status): the length, 0 when it does not fit.
pub fn write_status(row: &mut Row) -> i32 {
    let hooked = STATE.count.get();
    let mut total = 0u64;
    let mut distinct = 0u64;
    for i in 0..hooked as usize {
        let calls = count(&STATE.calls[i]) as u64;
        total = total.wrapping_add(calls);
        distinct += u64::from(calls != 0);
    }
    let mut marked = 0u32;
    let mut relay = 0u32;
    for i in 0..hooked as usize {
        marked = marked.wrapping_add(u32::from(STATE.block.at(i)));
        relay += u32::from(STATE.kinds.at2(i, 0) != 0);
    }
    row.int("installed", STATE.installed.get());
    row.text("mode", mode_name(STATE.mode.get()));
    row.uint("hooked", hooked);
    row.uint("marked", marked);
    row.uint("relay", relay);
    row.i64("captured", count(&STATE.captured));
    row.i64("unportable", count(&STATE.unportable));
    row.i64("too_long", count(&STATE.too_long));
    row.i64("queue_full", count(&STATE.queue_full));
    row.u64("calls", total);
    row.u64("exports_called", distinct);
    row.i64("blocked", count(&STATE.blocked));
    row.i64("boot", count(&STATE.boot_calls));
    row.i64("relayed", count(&STATE.relayed));
    row.i64("rows", count(&STATE.rows));
    row.i64("dropped", count(&STATE.dropped));
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.end()
}
