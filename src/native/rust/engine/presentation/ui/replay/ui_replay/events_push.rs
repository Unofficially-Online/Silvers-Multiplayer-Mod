//! The capture: whether a call is this client's own UI, and this client's event queue (C's ui_replay/capture.h).
use x4::{Ordering, os};

use super::c_api;
use super::refusals_note;
use super::state::STATE;
use super::types::{EVENT_FIT, QUEUE};

/// Whether this call runs in a client-local phase: the UI thread inside the UI's move, a presentation dispatch, the
/// presentation scope or a render slot, and not inside the claims' damage (C's uirep_local_phase).
pub fn local_phase() -> bool {
    if os::thread_id() != c_api::ui_thread() || !c_api::ui_scope_open() {
        return false;
    }
    if c_api::hit_apply_depth() != 0 {
        // the claims' damage: the simulation's (determinism/physics/hit_native)
        c_api::hit_apply_stock_bump();
        return false;
    }
    true
}

/// Whether a captured call becomes an event now: not replaying, not stopped, a local phase (C's uirep_capture_now).
pub fn capture_now() -> bool {
    STATE.replaying.load(Ordering::SeqCst) == 0 && STATE.stopped.get() == 0 && local_phase()
}

/// Queue one event of this client's slot, in call order (C's uirep_push); false = refused, nothing queued.
pub fn push(code: u32, data: &[u8]) -> bool {
    c_api::build_before_push(code);
    // the capture window: from the stock capture's start to the pilot's stop (read only when asked, as C)
    let live = || {
        let issued = c_api::stats_issued();
        c_api::capture_start() != 0 && issued >= c_api::capture_start() && issued <= c_api::pilot_stop()
    };
    let why = if !c_api::armed() || !c_api::capturing() {
        Some(c"not_capturing")
    } else if data.len() > EVENT_FIT {
        Some(c"too_long")
    } else if !live() {
        Some(c"not_live")
    } else if STATE.queue_count.get() as usize >= QUEUE {
        Some(c"queue_full")
    } else {
        None
    };
    if let Some(why) = why {
        refusals_note::note(refusals_note::op_name(code), x4::CText::of(why));
        return false;
    }
    let at = (STATE.queue_head.get() + STATE.queue_count.get()) as usize % QUEUE;
    let mut event = STATE.queue.at(at);
    event.op = code as u8;
    event.length = data.len() as u8;
    event.data[..data.len()].copy_from_slice(data);
    STATE.queue.set_at(at, event);
    STATE.queue_count.bump();
    STATE.captured.fetch_add(1, Ordering::SeqCst);
    true
}
