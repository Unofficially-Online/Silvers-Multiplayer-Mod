//! The FIND_ORDER status row and the census rows (FIND_ORDER_ROW), byte for byte as the C writes them.
use core::ffi::c_int;

use x4::{Ordering, Row};

use super::state::{STATE, read};
use super::types::{IDS, NAME_BYTES, RING, site};

/// The FIND_ORDER status row (C's find_order_status).
pub fn write_status(row: &mut Row<'_>) -> c_int {
    let install = &STATE.install;
    let c = &STATE.counters;
    let cursor = read(&c.cursor);
    let dropped = if cursor > RING as i64 { cursor - RING as i64 } else { 0 };
    row.int("armed", install.armed.get());
    row.int("installed", install.installed.get());
    row.int("active", install.active.load(Ordering::Relaxed));
    row.int("mode", install.mode.get());
    row.int("restored", install.restored.get());
    row.i64("calls", c.calls.load(Ordering::Relaxed));
    row.i64("applied", c.applied.load(Ordering::Relaxed));
    row.i64("observed", c.observed.load(Ordering::Relaxed));
    row.i64("passed", c.passed.load(Ordering::Relaxed));
    row.i64("threads", c.threads.load(Ordering::Relaxed));
    row.i64("empty", c.empty.load(Ordering::Relaxed));
    row.i64("candidates", c.candidates.load(Ordering::Relaxed));
    row.i64("duplicates", c.duplicates.load(Ordering::Relaxed));
    row.i64("unmapped", c.unmapped.load(Ordering::Relaxed));
    row.i64("reordered", c.reordered.load(Ordering::Relaxed));
    row.i64("collisions", c.collisions.load(Ordering::Relaxed));
    row.i64("oversize", c.oversize.load(Ordering::Relaxed));
    row.i64("unreadable", c.unreadable.load(Ordering::Relaxed));
    row.i64("foreign", c.foreign.load(Ordering::Relaxed));
    row.i64("records", cursor);
    row.i64("dropped", dropped);
    row.uint("ring", RING as u32);
    row.i64("failures", c.failures.load(Ordering::Relaxed));
    row.i64("created", c.created.load(Ordering::Relaxed));
    row.int("space_installed", install.space_installed.get());
    row.i64("space_calls", c.space_calls.load(Ordering::Relaxed));
    row.i64("space_candidates", c.space_candidates.load(Ordering::Relaxed));
    row.i64("space_reordered", c.space_reordered.load(Ordering::Relaxed));
    row.end()
}

/// The rows written so far (C's interlocked read of find_order_cursor); a row index below it exists.
pub fn read_cursor() -> i64 {
    read(&STATE.counters.cursor)
}

/// A row's script name as the row prints it: up to its first 0 (the last byte forced to 0), every byte <= 32,
/// > 126, '|' or ',' replaced by '_'.
fn clean_name(name: &[u8; NAME_BYTES]) -> [u8; NAME_BYTES] {
    let mut out = *name;
    out[NAME_BYTES - 1] = 0;
    for byte in out.iter_mut() {
        if *byte == 0 {
            break;
        }
        if *byte <= 32 || *byte > 126 || *byte == b'|' || *byte == b',' {
            *byte = b'_';
        }
    }
    out
}

/// Row `index` of the `cursor` rows written (the caller loaded the cursor once and checked `index < cursor`); an
/// evicted row says evicted=1 so a probe keeps going. C's find_order_row after its cursor check.
pub fn write_row(row: &mut Row<'_>, index: u64, cursor: i64) -> c_int {
    if cursor > RING as i64 && index < (cursor - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = STATE.ring.at((index % RING as u64) as usize);
    let name = clean_name(&r.name);
    let length = name.iter().position(|&b| b == 0).unwrap_or(NAME_BYTES);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.hex64("scope", r.scope);
    row.u64("ord", r.ordinal);
    row.uint("mode", u32::from(r.mode));
    row.uint("raw", r.raw);
    row.uint("dups", r.duplicates);
    row.uint("unmapped", r.unmapped);
    row.uint("n", r.count);
    row.uint("moved", r.moved);
    row.hex64("set", r.set);
    row.hex64("native", r.native);
    if length != 0 {
        row.chars("name", &name[..length]);
    } else {
        row.text("name", "-");
    }
    row.key("ids");
    for i in 0..(r.shown as usize).min(IDS) {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_hex_u64(r.ids[i]);
    }
    if r.shown == 0 {
        row.append_text("-");
    }
    row.text("site", if u32::from(r.site) == site::SPACE { "space" } else { "component" });
    row.end()
}
