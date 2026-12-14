//! The GRAVIDAR_DIGEST_ROW rows: one change of a unit or a field sector.
use core::ffi::c_int;
use core::sync::atomic::Ordering;

use x4::Row;

use super::c_api;
use super::state::{DigestRow, RING, RowKind, STATE};

/// The key class's letter: c created, else s.
fn klass_char(klass: u8) -> u8 {
    if u32::from(klass) == c_api::KEY_CREATED { b'c' } else { b's' }
}

/// index= tick= kind=<s|p|a> key=<class>:<key> first=: the key and the values every kind shares.
fn row_head(row: &mut Row<'_>, index: u64, r: &DigestRow, kind: &str) {
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.text("kind", kind);
    row.key("key");
    row.append_char(klass_char(r.klass));
    row.append_text(":");
    row.append_hex64(r.key);
    row.uint("first", u32::from(r.first));
}

/// Row `index` of the ring; 0 past the end. A row that was overwritten says evicted=1.
pub fn row(row: &mut Row<'_>, index: u64) -> c_int {
    let cursor = STATE.rows.load(Ordering::SeqCst);
    if STATE.ring.get().is_none() || index as i64 >= cursor {
        return 0;
    }
    if cursor > RING as i64 && index < (cursor - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let Some(ring) = STATE.ring.get() else { return 0 };
    let r = ring.at((index % RING as u64) as usize);
    if r.kind == RowKind::SECTOR.value() {
        row_head(row, index, &r, "s");
        row.int("attention", r.factor as i32);
        row.hex64("due", r.v[0]);
    } else if r.kind == RowKind::PASSIVE.value() {
        row_head(row, index, &r, "p");
        row.hex_digits("factor", r.factor, 8);
        row.hex_digits("class", r.extra, 8);
    } else {
        row_head(row, index, &r, "a");
        row.hex_digits("factor", r.factor, 8);
        row.hex_digits("class", r.extra, 8);
        row.hex64("scan", r.v[0]);
        row.hex64("due", r.v[1]);
        row.hex64("event", r.v[2]);
    }
    row.end()
}
