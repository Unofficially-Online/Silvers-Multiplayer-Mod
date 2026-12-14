//! Who samples: what a client draws (anim_listeners' answer: the render pass, a camera event, a cache build), and
//! with native_gate_anim_clock_present the render pass inside a presentation scope. 0: the simulation's or a
//! player's own code.
use x4::os;

use super::c_api;
use super::state::STATE;

/// The client's context of this sample, 0 none (C: animc_context).
pub fn context() -> u32 {
    if let Some(test) = STATE.local_test.get() {
        return test();
    }
    let local = c_api::listeners_context();
    if local != 0 || STATE.present_render.get() == 0 || os::thread_id() != c_api::ui_thread() {
        return local;
    }
    if c_api::presentation_open() != 0 && c_api::render_in_slot() != 0 { c_api::view_present() } else { 0 }
}
