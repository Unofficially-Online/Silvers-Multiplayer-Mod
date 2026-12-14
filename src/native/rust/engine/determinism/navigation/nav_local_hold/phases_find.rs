//! Which of this client's own phases the calling thread is in (C's nlh_scope): uirep_local_phase's set, read
//! here without its counter, and a client-only view call. Every flag is the UI thread's own: plain reads.
use super::c_api;
use super::types::Scope;

/// The phase of the calling thread: NONE on any other thread than the UI thread, outside the phases, and
/// inside the claims' damage (the simulation's), in C's order of the flags.
pub fn phase() -> Scope {
    let me = x4::os::thread_id();
    if me != x4::gate::frame_thread() {
        return Scope::NONE;
    }
    let scope = if c_api::presentation_open() {
        Scope::PRESENT
    } else if c_api::render_in_slot() {
        Scope::RENDER
    } else if c_api::dispatch_depth() > 0 {
        Scope::DISPATCH
    } else if in_view_call(me) {
        Scope::VIEW
    } else if c_api::ui_move_depth() > 0 {
        Scope::UI
    } else {
        Scope::NONE
    };
    if scope != Scope::NONE && c_api::claims_damage_applying() { Scope::NONE } else { scope }
}

/// Thread `me` is in a client-only view call (C's `rid_scope_thread && rid_scope_thread == me`).
fn in_view_call(me: u32) -> bool {
    let view_thread = c_api::view_scope_thread();
    view_thread != 0 && view_thread == me
}
