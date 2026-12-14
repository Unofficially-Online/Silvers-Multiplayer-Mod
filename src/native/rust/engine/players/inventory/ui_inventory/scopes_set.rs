//! A click's scope on this client: opened by the Lua half before one click, closed after it with the rows.
use x4::os;

use super::c_api;
use super::state::{STATE, bump};

/// Opens a click's scope: true, or false when the family cannot capture now (uiinv_scope_begin).
pub fn begin() -> bool {
    STATE.scope_open.set(false);
    STATE.record_length.set(0);
    STATE.record.set_at(0, 0);
    STATE.record_lost.set(false);
    if !STATE.armed.is_set()
        || os::thread_id() != c_api::ui_thread()
        || c_api::native_live() == 0
        || c_api::capturing() == 0
    {
        return false;
    }
    STATE.scope_open.set(true);
    bump(&STATE.counts.scopes);
    true
}

/// Closes it: nonzero when a call did not fit (the click is refused); the rows stay in the record
/// (uiinv_scope_end).
pub fn end() -> i32 {
    STATE.scope_open.set(false);
    let lost = STATE.record_lost.raw();
    if lost != 0 {
        bump(&STATE.counts.lost);
    }
    lost
}
