//! The census rows (ADDRESS_ORDER rows: a map's IDs in address order, IDS_PER_ROW a row) and its status row.
use core::sync::atomic::Ordering;

use x4::{Row, gate};

use super::state::STATE;
use super::types::{CENSUS_RING, CensusRowCells, Entry, IDS_PER_ROW};

/// The rows of one sampled map (C's ao_emit): at least one row, even for an empty map; rows past the ring are lost.
pub fn write_rows(when: u32, kind: u32, entries: &[Entry], partial: i32) {
    let total = entries.len();
    let mut at = 0usize;
    let mut part = 0u32;
    while at < total || part == 0 {
        let index = STATE.census_rows.fetch_add(1, Ordering::SeqCst);
        if index as u64 >= CENSUS_RING as u64 {
            return;
        }
        let ring = STATE.census_ring.get().expect("order_canon: ao_ring");
        let row = &ring.rows()[index as usize];
        let count = (total - at).min(IDS_PER_ROW);
        for i in 0..count {
            row.ids.set_at(i, entries[at + i].id);
        }
        row.at.set(if count > 0 { entries[at].address } else { 0 });
        row.total.set(total as u32);
        row.part.set(part);
        row.count.set(count as u32);
        row.when.set(when as u8);
        row.kind.set(kind as u8);
        row.partial.set(partial as u8);
        at += IDS_PER_ROW;
        part += 1;
    }
}

/// Census row `index` (C's ao_row after its first checks: the ring exists, `index` is a written row).
pub fn write_row(row: &mut Row<'_>, r: &CensusRowCells, index: u64) -> i32 {
    row.u64("index", index);
    row.text("when", if r.when.get() != 0 { "tick" } else { "arm" });
    row.text("kind", if r.kind.get() != 0 { "ware" } else { "macro" });
    row.uint("total", r.total.get());
    row.uint("part", r.part.get());
    row.uint("partial", u32::from(r.partial.get()));
    row.hex_u64("at", r.at.get());
    row.key("ids");
    for i in 0..r.count.get() as usize {
        row.append_text(if i > 0 { "," } else { "" });
        row.append_hex_digits(r.ids.at(i), 8);
    }
    row.end()
}

/// The ADDRESS_ORDER status row.
pub fn write_status(row: &mut Row<'_>) -> i32 {
    let totals = STATE.census_totals.get();
    row.int("armed", STATE.census_armed.raw());
    row.u64("frame", gate::tick());
    row.u64("tick", STATE.census_tick.get());
    row.int("sampled", STATE.census_sampled.load(Ordering::SeqCst));
    row.key("macros");
    row.append_u64(totals[0][0]);
    row.append_text("/");
    row.append_u64(totals[1][0]);
    row.key("wares");
    row.append_u64(totals[0][1]);
    row.append_text("/");
    row.append_u64(totals[1][1]);
    row.i64("rows", STATE.census_rows.load(Ordering::SeqCst));
    row.ctext("stage", STATE.census_stage.get());
    row.end()
}
