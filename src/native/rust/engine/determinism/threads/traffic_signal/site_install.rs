//! One site's six bytes switched with every other thread held by the thread freezer and none inside the call
//! (C: tsig_clear, tsig_switch).
use x4::thread::{CONTROL, Handle, sleep};
use x4::{image, patch};

use super::c_api;
use super::state::STATE;
use super::types::{CALL, SWITCH_ATTEMPTS};

/// A frozen thread stands outside site i's call (at its first byte it takes the old or the new one whole); false
/// when its context is unreadable.
fn thread_clear(thread: Option<Handle>, lo: usize) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip() as usize;
    !(rip > lo && rip < lo + CALL)
}

/// No frozen thread stands inside site i's call.
fn clear(i: usize) -> bool {
    let lo = image::address(c_api::site_rva(i)).value();
    (0..c_api::frozen_count()).all(|t| thread_clear(c_api::frozen_thread(t), lo))
}

/// Site i from `from` to `to`, tried up to SWITCH_ATTEMPTS times while a thread stands in the call; whether it
/// was written (false: the freezer failed, the site did not hold `from`, or the protection was refused).
pub fn switch(i: usize, from: &[u8; CALL], to: &[u8; CALL]) -> bool {
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            return false;
        }
        if !clear(i) {
            c_api::thaw();
            STATE.busy.set(STATE.busy.get().wrapping_add(1));
            sleep(1);
            continue;
        }
        let rva = c_api::site_rva(i);
        let ok = image::bytes_are(rva, from) && patch::write_code(image::address(rva), to);
        c_api::thaw();
        return ok;
    }
    false
}
