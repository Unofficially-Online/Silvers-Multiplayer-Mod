//! The DEATH_ALL status row (C's death_all_status), the DEATH_ALL_ROW and WRECK_CLOCK rows (C's death_all_row
//! and wreck_clock_row) and a fixture kill's DEATH row (C's lua_death).
use x4::c::c_int;
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{ALL_ROWS, EventCells, SELF_MASK, WRECK_ROWS};

/// The thread names of the wreck clock rows, by its number.
const THREADS: [&str; 3] = ["ui", "main", "other"];

/// all= slots= keyed= unkeyed= calls= failures= installed= restored=.
pub fn all_status_write(row: &mut Row<'_>) {
    row.int("all", STATE.all.load(Ordering::SeqCst));
    row.hex("slots", STATE.owned_slots.get());
    row.i64("keyed", STATE.all_keyed.load(Ordering::SeqCst));
    row.i64("unkeyed", STATE.all_unkeyed.load(Ordering::SeqCst));
    row.u64("calls", STATE.calls.get());
    row.u64("failures", STATE.failures.load(Ordering::SeqCst));
    row.int("installed", STATE.installed.get());
    row.int("restored", STATE.restored.get());
}

/// Keyed death `index` (index= tick= key= reason= time= clock=, or index= evicted=1); 0 past the last.
pub fn all_row_write(index: u64, row: &mut Row<'_>) -> c_int {
    let count = STATE.all_row_count.get();
    if index >= count {
        return 0;
    }
    if count > ALL_ROWS && index < count - ALL_ROWS {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &STATE.all_ring[(index % ALL_ROWS) as usize];
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex64("key", r.key.get());
    row.uint("reason", r.reason.get());
    row.hex64("time", r.time.get());
    row.hex64("clock", r.clock.get());
    row.end()
}

/// Wreck pose read `index` (index= tick= self= time= cur= prev= thread= chain=, or index= evicted=1); 0 past
/// the last.
pub fn wreck_row_write(index: u64, row: &mut Row<'_>) -> c_int {
    let count = STATE.wreck_count.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    let rows = WRECK_ROWS as i64;
    if count > rows && index < (count - rows) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &STATE.wreck_ring[(index % WRECK_ROWS) as usize];
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex_u64("self", r.this.get() & SELF_MASK);
    row.hex64("time", r.time.get());
    row.hex64("cur", r.cur.get());
    row.hex64("prev", r.prev.get());
    row.text("thread", THREADS[usize::from(r.thread.get()).min(2)]);
    row.key("chain");
    row.append_hex(r.chain[0].get());
    for cell in &r.chain[1..] {
        row.append_text(",");
        row.append_hex(cell.get());
    }
    row.end()
}

/// id= tick= call= reason= time= rng_before= rng_after= of a fixture kill.
pub fn event_write(event: &EventCells, row: &mut Row<'_>) {
    row.uint("id", event.actor.get());
    row.u64("tick", event.tick.get());
    row.u64("call", event.call.get());
    row.uint("reason", event.reason.get());
    row.hex64("time", event.time.get());
    row.hex64("rng_before", event.before.get());
    row.hex64("rng_after", event.after.get());
}
