//! The figure's status row, written as C's status calls wrote it.
use x4::{Ordering, Row};

use super::state::STATE;

/// "figure=<n>/<own id hex>/<skips>/<named>/<kept>/<refreshes>/<cell> why=<reason>@<rva hex>" (ffig_status).
pub fn status(row: &mut Row) {
    row.key("figure");
    row.append_int(STATE.installed.raw() + STATE.picks_installed.raw());
    row.append_text("/");
    row.append_hex_u64(STATE.own_id.load(Ordering::SeqCst) as u64);
    row.append_text("/");
    row.append_i64(STATE.skips.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_i64(STATE.pick_named.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_i64(STATE.pick_kept.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_i64(STATE.pick_refreshes.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_int(i32::from(!STATE.pick_cell.get().is_null()));
    row.key("why");
    row.append_ctext(STATE.why.get());
    row.append_text("@");
    row.append_hex(STATE.why_rva.get());
}
