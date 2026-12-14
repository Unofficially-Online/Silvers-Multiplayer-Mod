//! Snapshot the wire state under the shared lock before deciding if this thread can read it.
use x4::{Row, os};

use super::c_api as c;

/// A stopped fixture may report the failure without adopting a UI thread.
pub fn status(out: &mut [u8; 640]) -> Option<usize> {
    c::lock_wire();
    let active = c::active();
    let reason = c::reason();
    let issued = c::issued();
    let completed = c::completed();
    let stopped =
        c::boot_mode() != 0 && c::used() != 0 && c::enabled() != 0 && c::finishing() != 0 && active == 0;
    c::unlock_wire();
    if !stopped {
        let allowed = if active != 0 { c::accept_ui() != 0 } else { os::thread_id() == c::ui_thread() };
        if !allowed {
            return None;
        }
    }
    let length = Row::begin(out)
        .ctext("schema", c::schema())
        .uint("configured", c::configured.get())
        .int("frames", c::frame_count())
        .uint("last", c::limit.get())
        .i64("calls", c::frame_calls())
        .i64("returns", c::frame_returns())
        .i64("failures", c::frame_failures())
        .hex64("saved", c::failure_id.get())
        .ctext("stage", c::current_stage())
        .uint("wire", c::enabled())
        .uint("draining", c::draining())
        .uint("closed", c::closed())
        .uint("terminal_restored", c::terminal_restored())
        .ctext("wire_stage", c::wire_stage())
        .uint("active", active)
        .uint("reason", reason)
        .u64("issued", issued)
        .u64("completed", completed)
        .end_or_negative();
    usize::try_from(length).ok()
}
