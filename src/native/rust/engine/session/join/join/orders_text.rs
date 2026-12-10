//! PORD's classes for the JOIN status row: "rva=count" pairs of the commonest order vtables, "-" when none.
use x4::Row;

use super::orders_walk::{CLASSES, Classes};

/// Room an entry needs past the text so far (C's `at + 24 < cap`): one entry is at most 20 bytes.
const ENTRY_ROOM: usize = 24;

/// C's join_pord_text: "%x=%u" per class, comma-separated, while 24 bytes stay free; "-" when nothing was written.
pub fn write_classes(row: &mut Row<'_>, capacity: usize, classes: &Classes) {
    row.finish(); // C's out[0] = 0
    for k in 0..CLASSES {
        if classes.vtables[k] == 0 || row.len() + ENTRY_ROOM >= capacity {
            break;
        }
        row.append_text(if k > 0 { "," } else { "" })
            .append_hex(classes.vtables[k])
            .append_text("=")
            .append_uint(classes.counts[k]);
    }
    if row.is_empty() {
        row.append_text("-");
    }
}
