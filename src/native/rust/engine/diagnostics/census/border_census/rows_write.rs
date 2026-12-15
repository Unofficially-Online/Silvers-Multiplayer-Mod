//! The BORDER_ROW rows: one per pair of the table.
use core::ffi::c_int;

use x4::Row;

use super::state::{KINDS, NAMES, ROWS, STATE};

/// The text of a name buffer up to its 0, "-" when empty.
fn name_text(name: &[u8]) -> &[u8] {
    let end = name.iter().position(|&b| b == 0).unwrap_or(name.len());
    if end == 0 { b"-" } else { &name[..end] }
}

/// Row `index` (0..ROWS-1) of the table: 0 an empty slot, -1 past the end.
pub fn row(row: &mut Row<'_>, index: u32) -> c_int {
    let Some(table) = STATE.table.get() else { return -1 };
    if index as usize >= ROWS {
        return -1;
    }
    let pair = table.at(index as usize);
    if pair.key == 0 {
        return 0;
    }
    let kind = NAMES[(pair.kind as usize).min(KINDS - 1)];
    row.text("kind", kind);
    row.uint("keyword", pair.keyword);
    row.u64("count", pair.count);
    row.u64("first", pair.first);
    row.chars("from", name_text(&pair.from));
    row.chars("to", name_text(&pair.to));
    row.end()
}
