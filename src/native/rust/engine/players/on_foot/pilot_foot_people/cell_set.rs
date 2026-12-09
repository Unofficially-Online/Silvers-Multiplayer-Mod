//! The cell the stub ORs in: 1 while any slot 2..N's player walks, set before each person's Move.
use x4::c::c_uint;

use super::c_api;
use super::types::LAST_SLOT;

/// True while any slot 2..N's player walks (pfppl_walks).
fn walks() -> bool {
    (2..=LAST_SLOT).any(|k: c_uint| !c_api::walker_of(k).is_null())
}

/// Before each person's Move, on the main thread: the cell from who walks (pfppl_refresh).
pub fn refresh() {
    if c_api::installed() == 0 || x4::os::thread_id() != c_api::ui_thread() {
        return;
    }
    let now = u8::from(c_api::active() != 0 && walks());
    if now != c_api::cell() {
        c_api::set_cell(now);
        c_api::count_changes();
    }
}
