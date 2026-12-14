//! The probe asks for an absolute row index. Resolve the portable key after unlocking the ring.
use x4::Row;

use super::c_api;
use super::types::{AGREED, DEADLINE, KEY_NONE, LOOK_ROWS, SHOWN_ROWS};

/// Use C's critical section when initialized, checking readiness separately at entry and exit.
pub fn locked<T>(body: impl FnOnce() -> T) -> T {
    if c_api::lock_ready() != 0 {
        c_api::enter();
    }
    let value = body();
    if c_api::lock_ready() != 0 {
        c_api::leave();
    }
    value
}

/// Emit the eviction marker for an index below the oldest retained one.
fn evicted(row: &mut Row<'_>, index: u64, count: i64, size: u64) -> bool {
    if count > size as i64 && index < count as u64 - size {
        row.u64("index", index);
        row.text("evicted", "1");
        true
    } else {
        false
    }
}

/// Write a shown octree, leaving the output untouched when no such index has been published.
pub fn shown<'a>(index: u64, begin: impl FnOnce() -> Row<'a>) -> i32 {
    let count = c_api::shown_count();
    if index as i64 >= count {
        return 0;
    }
    let mut row = begin();
    if evicted(&mut row, index, count, SHOWN_ROWS) {
        return row.end();
    }
    let entry = locked(|| c_api::shown((index % SHOWN_ROWS) as u32));
    let mut class = KEY_NONE;
    let key = c_api::world_key(entry.id, &mut class);
    row.u64("index", index);
    row.u64("tick", entry.tick);
    row.hex64("key", key);
    row.uint("klass", class);
    row.uint("flag", u32::from(entry.flag));
    row.uint("joined", u32::from(entry.joined));
    row.u64("us", entry.micros);
    if row.fits() && c_api::snapshot() != 0 {
        row.uint("snapshot", u32::from(entry.snapshot));
    }
    if row.fits() && c_api::mode() >= DEADLINE {
        row.hex64("content", entry.content);
        row.u64("cells", entry.cells);
    }
    if row.fits() && c_api::mode() == DEADLINE {
        row.u64("due", entry.due);
    } else if row.fits() && c_api::mode() == AGREED {
        row.u64("index", entry.index);
        row.u64("assigned", entry.due);
    }
    row.end()
}

/// Write a lookup, beginning the output before rejecting a future index as noct_look_text does.
pub fn lookup<'a>(index: u64, begin: impl FnOnce() -> Row<'a>) -> i32 {
    let count = c_api::lookup_count();
    let mut row = begin();
    if index as i64 >= count {
        return 0;
    }
    if evicted(&mut row, index, count, LOOK_ROWS) {
        return row.end();
    }
    let entry = locked(|| c_api::lookup((index % LOOK_ROWS) as u32));
    let mut class = KEY_NONE;
    let key = c_api::world_key(entry.id, &mut class);
    row.u64("index", index);
    row.u64("tick", entry.tick);
    row.ctext("site", c_api::site_label(entry.site));
    row.hex64("key", key);
    row.uint("klass", class);
    row.uint("flag", u32::from(entry.flag));
    row.uint("ask", u32::from(entry.ask));
    row.ctext("result", c_api::result_label(entry.result));
    row.uint("count", entry.count);
    row.end()
}
