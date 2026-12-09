//! The filter at the four view switches: one of the four view events is released as PostEvent releases a
//! dispatched one (its deleting destructor) and not posted; any other event goes to X4's PostEvent.
use core::sync::atomic::Ordering;

use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::{DELETE_FREES, KINDS};

/// Which of the four view events `event` is, by its vtable; None for another event or an unreadable one
/// (C's vev_kind, -1).
pub fn event_kind(event: Address) -> Option<usize> {
    let base = STATE.base.get();
    if event.is_null() || base.is_null() {
        return None;
    }
    let vtable = event.read::<usize>()?;
    (0..KINDS).find(|&kind| vtable == image::address_in(base, c_api::site_vtable(kind)).value())
}

/// X4's PostEvent at the four view switches: 0 for a dropped view event, else what PostEvent answers
/// (C's vev_post).
pub fn post_filter(source: Address, event: Address, time: f64, immediate: u8) -> usize {
    let kind = if STATE.on.load(Ordering::Relaxed) != 0 { event_kind(event) } else { None };
    if let Some(kind) = kind {
        STATE.dropped[kind].fetch_add(1, Ordering::SeqCst);
        c_api::event_release(event, DELETE_FREES);
        return 0;
    }
    STATE.passed.fetch_add(1, Ordering::SeqCst);
    c_api::event_post(source, event, time, immediate)
}
