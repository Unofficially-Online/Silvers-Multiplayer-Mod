//! Drawing: the thread is marked while this client's own figure is drawn, and its body is not queued then.
use x4::data::component;
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;

/// X4's NPC draw entry (the hooked slot): the thread is marked while this client's own figure draws (ffig_draw).
pub fn draw(object: Address, call: impl FnOnce()) {
    // C's InterlockedCompareExchange64(&ffig_own_id, 0, 0): a full-barrier read.
    let own = STATE.own_id.load(Ordering::SeqCst) as u64;
    let mine = own != 0
        && !object.is_null()
        && object.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(own);
    let was = c_api::hiding();
    if mine {
        c_api::set_hiding(1);
    }
    call();
    c_api::set_hiding(was);
}

/// The body's queueing as the NPC routine calls it: nothing on a marked thread (ffig_body).
pub fn body(call: impl FnOnce()) {
    if c_api::hiding() != 0 {
        STATE.skips.fetch_add(1, Ordering::SeqCst);
        return;
    }
    call();
}
