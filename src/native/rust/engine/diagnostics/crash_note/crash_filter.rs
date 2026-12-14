//! The last-chance filter: one CRASH line, then X4's own filter (C's crash_note_filter).
use x4::Ordering;
use x4::guard::ExceptionInfo;

use super::note_write;
use super::state::STATE;
use super::types::CONTINUE_SEARCH;

/// One CRASH line when armed (once), then X4's own filter with the same exception: its answer, or search on.
pub fn run(info: Option<&ExceptionInfo>) -> i32 {
    let arming = &STATE.arming;
    if arming.armed.load(Ordering::SeqCst) != 0 && arming.entered.swap(1, Ordering::SeqCst) == 0 {
        let line = STATE.buffers.line.bytes_mut();
        note_write::line("CRASH", info.expect("info"), line);
    }
    match arming.previous.get() {
        Some(previous) => previous.call(info),
        None => CONTINUE_SEARCH,
    }
}
