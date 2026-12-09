//! The ANIM_LISTENERS row: installed, why, the counters, the holds per scope, the last hold, the served digest.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// installed= why= calls= waiting= held= last= served= digest= (C: animl_status; its length, not status_end).
pub fn status(row: &mut Row) {
    row.int("installed", STATE.installed.get());
    row.ctext("why", STATE.why.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("waiting", STATE.waiting.load(Ordering::SeqCst));
    row.key("held");
    for scope in c_api::SCOPES_SHOWN {
        row.append_i64(STATE.held[scope as usize].load(Ordering::SeqCst));
        row.append_text("/");
    }
    row.append_i64(STATE.held_cache.load(Ordering::SeqCst));
    row.key("last");
    row.append_u64(STATE.last_tick.get());
    row.append_text(":");
    row.append_uint(STATE.last_scope.get());
    row.append_text(":");
    row.append_hex64(STATE.last_state.get());
    row.i64("served", STATE.served.load(Ordering::SeqCst));
    row.hex64("digest", STATE.served_digest.get());
}
