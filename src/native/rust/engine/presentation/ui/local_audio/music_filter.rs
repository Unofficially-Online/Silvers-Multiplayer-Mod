//! A music call's way: a call from one of X4's Player sites is about the player X4 moves there; it reaches the
//! music system only on that player's own client. Every other call passes as it came.
use core::sync::atomic::Ordering;

use x4::{gate, image};

use super::c_api;
use super::state::STATE;

/// The caller runs on X4's frame thread (a test's answer when a test set one) (C: laud_frame_thread).
fn on_frame_thread() -> bool {
    match STATE.thread_test.get() {
        Some(test) => test() != 0,
        None => gate::on_frame_thread(),
    }
}

/// The slot a music call returning to `back` is about; 0 when it is not a Player site or not on the frame thread
/// (C: laud_music_source).
pub fn source(back: usize) -> u32 {
    let base = c_api::image_base();
    let site = c_api::PLAYER_SITES.iter().any(|rva| back == image::address_in(base, *rva).value());
    if !site || !on_frame_thread() {
        return 0;
    }
    let scope = c_api::scope_slot();
    if scope != 0 {
        return scope;
    }
    if c_api::present_open() {
        return c_api::own_slot();
    }
    1
}

/// Whether the music call returning to `back` reaches the music system; counted (C: laud_music_keep).
pub fn keep(back: usize) -> bool {
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    if STATE.on.get() == 0 || !gate::active() {
        return true;
    }
    let source = source(back);
    if source == 0 {
        STATE.other.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    if source == c_api::own_slot() {
        STATE.own.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    STATE.dropped.fetch_add(1, Ordering::SeqCst);
    false
}
