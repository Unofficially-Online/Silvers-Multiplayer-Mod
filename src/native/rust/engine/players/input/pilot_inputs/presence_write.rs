//! Save all non-host slots for join and show only named absent slots in the status row.
use x4::Row;

use super::c_api as c;
use super::presence_resolve::absent;
use super::types::SLOTS;

/// The signed tick format represents a missing endpoint as -1.
fn triple(row: &mut Row<'_>, index: usize, separator: &str) {
    row.append_i64(c::first(index) as i64);
    row.append_text(separator).append_i64(c::until(index) as i64);
    row.append_text(separator).append_i64(c::enrollment(index) as i64);
}

/// The versioned join state includes a triple for every slot after the host.
pub fn state(row: &mut Row<'_>) {
    row.append_text("1|").append_hex(c::absent.get());
    for i in 1..SLOTS as usize {
        if !row.fits() {
            break;
        }
        row.append_text("|");
        triple(row, i, ",");
    }
}

/// The pilot diagnostic adds only the triples for slots in the absence mask.
pub fn status(row: &mut Row<'_>) {
    row.append_text(" absent=").append_hex(c::absent.get());
    row.append_text(" absent_skips=").append_i64(c::skips());
    for slot in 2..=SLOTS {
        if !row.fits() {
            break;
        }
        if absent(slot) {
            row.append_text(" h").append_uint(slot).append_text("=");
            triple(row, (slot - 1) as usize, "/");
        }
    }
}
