//! Engine event's part of the ENGINE_REFRESH_RNG status row.
use x4::{Ordering, Row};

use super::state::STATE;

/// event=installed/kept/removed repair=ships/missing/posted/tick all=passes/posted us=, why (C's eev_status).
pub fn status_write(row: &mut Row<'_>) {
    row.key("event")
        .append_int(STATE.installed.get())
        .append_text("/")
        .append_i64(STATE.kept.load(Ordering::SeqCst))
        .append_text("/")
        .append_i64(STATE.removed.load(Ordering::SeqCst));
    row.key("repair")
        .append_u64(STATE.ships.get())
        .append_text("/")
        .append_u64(STATE.missing.get())
        .append_text("/")
        .append_u64(STATE.posted.get())
        .append_text("/")
        .append_u64(STATE.repair_tick.get());
    row.key("all").append_u64(STATE.passes.get()).append_text("/").append_u64(STATE.all.get());
    row.u64("us", STATE.us.get());
    row.word_ctext(STATE.why.get());
}
