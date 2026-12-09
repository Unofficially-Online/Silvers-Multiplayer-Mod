//! The peer links' status row (gate.peer_status): the link state, the window, the counters, F and the last tick,
//! the crypto and NAT modules' names. The text is C's snprintf's, byte for byte.
use core::ffi::c_int;

use x4::Row;

use super::c_api::{crypto_armed, crypto_name, nat_name};
use super::state::STATE;
use super::types::LINKS_FAILED;

/// The link states' names, LINKS_* order.
const NAMES: [&str; 5] = ["off", "hello", "active", "refused", "failed"];

/// Writes the row (C's peer_status): its length, or 0 when it does not fit or could not be made.
pub fn write_status(row: &mut Row<'_>, capacity: usize) -> c_int {
    let links = STATE.links.get();
    row.append_text("peer=").append_text(NAMES[if links <= LINKS_FAILED { links as usize } else { 0 }]);
    row.append_text(" window=").append_int(STATE.window.get());
    row.append_text(" sent=").append_u64(STATE.sent.get());
    row.append_text(" received=").append_u64(STATE.received.get());
    row.append_text(" peer_runs=").append_u64(STATE.runs.get());
    row.append_text(" peer_first=").append_u64(STATE.first.get());
    row.append_text(" relay_first=").append_u64(STATE.relay_first.get());
    row.append_text(" lead_us=").append_u64(STATE.lead_us.get());
    row.append_text(" behind_max=").append_u64(STATE.behind_max.get());
    row.append_text(" final=").append_u64(STATE.final_tick.get());
    row.append_text(" last=").append_u64(STATE.last_tick.get());
    row.append_text(" dropped=").append_u64(STATE.dropped.get());
    row.append_text(" duplicates=").append_u64(STATE.duplicates.get());
    row.append_text(" stale=").append_u64(STATE.stale.get());
    row.append_text(" unreachable=").append_u64(STATE.unreachable.get());
    row.append_text(" crypto=");
    if crypto_armed() {
        row.append_text("wire");
    } else {
        row.append_ctext(crypto_name());
    }
    row.append_text(" nat=").append_ctext(nat_name());
    row.append_text(" forged=").append_u64(STATE.forged.get());
    let n = row.length();
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}
