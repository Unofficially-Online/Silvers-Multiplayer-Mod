//! Change rows: each keyed unit or field sector against its last state.
use core::sync::atomic::Ordering;

use x4::Cell;

use super::state::{DigestRow, Last, NO_ROW, RING, RowKind, STATE, TABLE, count};

/// The mixer of the digests and the table's hash (ours).
pub fn mix(x: u64) -> u64 {
    let mut x = x;
    x ^= x >> 33;
    x = x.wrapping_mul(0xff51_afd7_ed55_8ccd);
    x ^= x >> 33;
    x = x.wrapping_mul(0xc4ce_b9fe_1a85_ec53);
    x ^= x >> 33;
    x
}

/// The key's slot in the last-state table and whether it is new; None when the table is full.
fn slot(key: u64) -> Option<(usize, bool)> {
    let table = STATE.table.get()?;
    let mut h = (mix(key) & (TABLE as u64 - 1)) as usize;
    for _ in 0..TABLE {
        let entry = table.at(h);
        if entry.key == key {
            return Some((h, false));
        }
        if entry.key == 0 {
            if STATE.table_count.get() >= (TABLE / 4 * 3) as u64 {
                count(&STATE.table_full);
                return None;
            }
            let mut entry = entry;
            entry.key = key;
            table.set_at(h, entry);
            count(&STATE.table_count);
            return Some((h, true));
        }
        h = (h + 1) & (TABLE - 1);
    }
    count(&STATE.table_full);
    None
}

/// Puts one change row into the ring.
fn push(kind: RowKind, klass: u32, key: u64, factor: u32, extra: u32, v: &[u64; 3], first: bool) {
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let mut row: DigestRow = NO_ROW;
    row.tick = STATE.tick.get();
    row.key = key;
    row.v = *v;
    row.factor = factor;
    row.extra = extra;
    row.kind = kind.value();
    row.klass = klass as u8;
    row.first = u8::from(first);
    if let Some(ring) = STATE.ring.get() {
        ring.set_at((index as u64 % RING as u64) as usize, row);
    }
}

/// A new entry's state; and whether it is the untouched kind that needs no row.
fn first_sighting(h: usize, kind: RowKind, factor: u32, extra: u32, times: u64, v: &[u64; 3]) -> bool {
    let Some(table) = STATE.table.get() else { return false };
    let mut last: Last = table.at(h);
    last.times = times;
    last.factor = factor;
    last.extra = extra;
    last.kind = kind.value();
    table.set_at(h, last);
    let unset = (-1.0f64).to_bits();
    let one_bits = 1.0f32.to_bits();
    let pristine = kind != RowKind::SECTOR
        && factor == one_bits
        && (kind == RowKind::PASSIVE || (v[0] == unset && v[1] == unset && v[2] == unset));
    !pristine
}

/// Rows of one keyed unit or field sector against its last state.
pub fn track(kind: RowKind, klass: u32, key: u64, factor: u32, extra: u32, v: &[u64; 3]) {
    if STATE.row_ticks.get() == 0 || STATE.table.get().is_none() || STATE.ring.get().is_none() {
        return;
    }
    let found = slot(key);
    let times = mix(v[0] ^ mix(v[1] ^ mix(v[2])));
    let Some((h, fresh)) = found else {
        count(&STATE.row_drop);
        return;
    };
    if fresh {
        if first_sighting(h, kind, factor, extra, times, v) {
            push(kind, klass, key, factor, extra, v, true);
        }
        return;
    }
    let Some(table) = STATE.table.get() else { return };
    let mut last = table.at(h);
    let factor_changed = last.factor != factor;
    let other_changed = last.times != times || last.extra != extra || last.kind != kind.value();
    last.times = times;
    last.factor = factor;
    last.extra = extra;
    last.kind = kind.value();
    table.set_at(h, last);
    if !factor_changed && !other_changed {
        return;
    }
    if kind == RowKind::SECTOR || factor_changed || STATE.tick.get() <= u64::from(STATE.row_ticks.get()) {
        push(kind, klass, key, factor, extra, v, false);
    }
}

/// Adds to a digest cell.
pub fn add(cell: &Cell<u64>, value: u64) {
    cell.set(cell.get().wrapping_add(value));
}
