//! Join package field v1|zone:count:mask in lowercase hex, ordered by slot in the saver's table.
use x4::Row;

use super::c_api as c;
use super::types::NOTES;

/// Write the prefix before taking the shared lock and the empty marker after releasing it.
pub fn encode(row: &mut Row<'_>) -> i32 {
    row.append_text("v1|");
    let mut any = false;
    c::active_lock.with_shared(|| {
        for i in 0..NOTES {
            if !row.fits() {
                break;
            }
            let entry = c::note(i);
            if entry.used.get() == 0
                || entry.mask.get() == 0
                || entry.zone.get() == 0
                || entry.count.get() == u32::MAX
            {
                continue;
            }
            if any {
                row.append_text(";");
            }
            row.append_hex_u64(entry.zone.get());
            row.append_text(":").append_hex(entry.count.get());
            row.append_text(":").append_hex_u64(entry.mask.get());
            any = true;
        }
    });
    if row.fits() && !any {
        row.append_text("-");
    }
    row.end()
}
