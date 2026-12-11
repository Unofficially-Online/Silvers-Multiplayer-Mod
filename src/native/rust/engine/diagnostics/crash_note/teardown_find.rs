//! Whether a session world's teardown has begun (C's crash_note_teardown_seen): only the session's counts.
use core::ffi::c_int;
use x4::{Ordering, gate};

use super::c_api;
use super::state::STATE;

/// 1 once a session world's teardown was seen (kept once seen), else 0; the start menu's does not count.
pub fn seen() -> c_int {
    let teardown = &STATE.teardown;
    if teardown.seen.load(Ordering::SeqCst) != 0 {
        return 1;
    }
    if (!c_api::gate_active() && teardown.left.load(Ordering::SeqCst) == 0)
        || gate::tick() == 0
        || !c_api::world_going()
    {
        return 0;
    }
    teardown.seen.store(1, Ordering::SeqCst);
    1
}
