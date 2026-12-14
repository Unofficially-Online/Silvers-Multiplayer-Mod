//! The status part " fresh=on/read/changed/refused/why" the input times row carries.
use x4::Row;

use super::state::STATE;

/// The part's text (the caller's `row.end()` answers its length, 0 when it does not fit).
pub fn status(row: &mut Row) {
    row.append_text(" fresh=")
        .append_int(STATE.on.raw())
        .append_text("/")
        .append_u64(STATE.read.get())
        .append_text("/")
        .append_u64(STATE.changed.get())
        .append_text("/")
        .append_u64(STATE.refused.get())
        .append_text("/")
        .append_ctext(STATE.why.get());
}
