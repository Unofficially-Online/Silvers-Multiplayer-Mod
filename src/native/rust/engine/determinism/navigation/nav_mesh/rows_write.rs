//! Build rows resolve the object's identity on the reader's thread, after unlocking.
use x4::Row;

use super::c_api as c;
use super::types::{GENERATE, KEY_NONE, RING};

/// Check lock readiness independently at entry and exit, including during early startup.
pub fn locked<T>(body: impl FnOnce() -> T) -> T {
    if c::lock_ready() != 0 {
        c::enter();
    }
    let result = body();
    if c::lock_ready() != 0 {
        c::leave();
    }
    result
}

/// Begin even an absent row. Old indices receive a short eviction marker instead.
pub fn build<'a>(index: u64, begin: impl FnOnce() -> Row<'a>) -> i32 {
    let count = c::row_count();
    let mut row = begin();
    if index as i64 >= count {
        return 0;
    }
    if count > RING as i64 && index < count as u64 - RING {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = locked(|| c::build_row((index % RING) as u32));
    let mut class = KEY_NONE;
    let key = c::world_key(r.id, &mut class);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.text("kind", if r.kind == GENERATE { "generate" } else { "regenerate" });
    row.hex64("key", key);
    row.uint("klass", class);
    row.uint("joined", u32::from(r.joined));
    row.hex64("time", r.time);
    row.u64("us", r.micros);
    row.u64("take", r.take);
    row.uint("async", u32::from(r.background));
    row.u64("gather_us", r.gather_us);
    row.u64("prep_us", r.prep_us);
    row.u64("wait_us", r.wait_us);
    row.u64("stall_us", r.stall_us);
    row.u64("tiles", r.tiles);
    row.u64("kept", r.kept);
    row.u64("skipped", r.skipped);
    row.u64("geoms", r.geoms);
    row.u64("est_us", r.est_us);
    row.u64("k", r.k);
    row.u64("merged", r.merged);
    row.hex64("snap", r.snap);
    row.end()
}
