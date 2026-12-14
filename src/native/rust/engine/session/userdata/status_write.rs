//! The USERDATA_VIEW status row (udv_status; one snprintf in C).
use x4::data::game_client;
use x4::{Ordering, Row};

use super::c_api;
use super::documents_read::{children, document};
use super::state::STATE;

/// The row into `row`: its length, 0 when it does not fit (udv_status).
pub fn status(row: &mut Row<'_>, capacity: usize) -> i32 {
    let (mut a, mut b) = (0usize, 0usize);
    if STATE.armed.get() != 0 {
        a = children(document(game_client::USERDATA)).1;
        b = children(document(game_client::USERDATA_SIGNED)).1;
    }
    let counts = &STATE.counts;
    let last_sim = STATE.last_sim.get().map(|c| c as u8);
    row.append_text("armed=");
    row.append_int(STATE.armed.get());
    row.append_text(" why=");
    row.append_ctext(STATE.why.get());
    row.append_text(" moved=");
    row.append_i64(counts.moved.load(Ordering::SeqCst));
    row.append_text(" shadow=");
    row.append_uint(c_api::shadow_count());
    row.append_text(" store=");
    row.append_u64(a as u64);
    row.append_text("/");
    row.append_u64(b as u64);
    row.append_text(" ui_writes=");
    row.append_i64(counts.ui_writes.load(Ordering::SeqCst));
    row.append_text(" ui_reads=");
    row.append_i64(counts.ui_reads.load(Ordering::SeqCst));
    row.append_text(" shadow_hits=");
    row.append_i64(counts.shadow_hits.load(Ordering::SeqCst));
    row.append_text(" sim_writes=");
    row.append_i64(counts.sim_writes.load(Ordering::SeqCst));
    row.append_text(" last_sim=");
    if last_sim[0] != 0 {
        row.append_chars(&last_sim);
    } else {
        row.append_text("-");
    }
    row.append_text(" full=");
    row.append_i64(counts.full.load(Ordering::SeqCst));
    row.append_text(" saved=");
    row.append_i64(counts.saved_keys.load(Ordering::SeqCst));
    row.append_text(" restored=");
    row.append_i64(counts.restored_keys.load(Ordering::SeqCst));
    row.append_text(" removed=");
    row.append_i64(counts.restore_removed.load(Ordering::SeqCst));
    let n = row.length();
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}
