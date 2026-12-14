//! The cut counts' row: cuts=<all> names=<method>:<cuts>,... (- when none) more=<beyond the list> (srow_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// The row (srow_status).
pub fn status(row: &mut Row<'_>) {
    let named = STATE.name_count.get();
    row.i64("cuts", STATE.cuts.load(Ordering::SeqCst));
    row.text("names", if named != 0 { "" } else { "-" });
    let mut i = 0;
    while row.fits() && i < named {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_chars(&STATE.names.at(i as usize).map(|c| c as u8));
        row.append_text(":");
        row.append_u64(STATE.name_cuts.at(i as usize));
        i += 1;
    }
    row.u64("more", STATE.unnamed.get());
}
