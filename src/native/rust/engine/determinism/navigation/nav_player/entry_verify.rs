//! The main thread's tick check: the entry still ours and the pinned code unchanged, else stop 95
//! (C: nav_player_check).
use x4::Ordering;

use super::c_api;
use super::state::{STATE, stage};

/// True while nothing failed and the entry and pins hold; the first change is named and counted.
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if c_api::owned() == 0 {
        Some(c"entry_changed")
    } else if c_api::pins() == 0 {
        Some(c"block_changed")
    } else {
        None
    };
    let Some(why) = why else {
        return true;
    };
    stage(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}
