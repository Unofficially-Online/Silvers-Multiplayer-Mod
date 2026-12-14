//! Shape order: compound children stay in build order on every client, whatever the asset loader's timing. A
//! stand-in child replaced after its collision file loaded goes back to its stand-in's index; 'wait' repeats the
//! step's pre-pass until no request waits; 'sync' loads a missing file before the part is built. Every replaced
//! body gets the mass of its final shape. Stop 135. On in every session: native_gate_shape_order = 'sync',
//! native_gate_shape_keep = true. C twin: determinism/physics/shape_order.h. History: docs/native/history/shape_order.md

pub mod c_api;

mod child_write;
mod file_count;
mod file_find;
mod hang_write;
mod hook_arm;
mod hook_restore;
mod keep_set;
mod lua_export;
mod notify_filter;
mod prepass_apply;
mod removal_latch;
mod request_filter;
mod site_verify;
mod state;
mod status_write;
mod types;

use core::ffi::CStr;

use x4::{CText, Ordering};

use state::STATE;
use types::BOOT_ADMITTED;

/// A failure: the stage named, the failure counted (the next tick check stops the gate); always false (C's
/// sorder_fail).
pub fn fail(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(why));
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// In-place moves and mass requests: every frame after arming, the MoveWorker only, no failure yet (C's
/// sorder_ready).
pub fn ready() -> bool {
    STATE.installed.is_set()
        && c_api::stats_active() != 0
        && x4::os::thread_id() == c_api::ui_thread()
        && STATE.failures.load(Ordering::SeqCst) == 0
}

/// Waiting and synchronous loads: admitted frames only (C's sorder_live).
pub fn live() -> bool {
    ready() && c_api::boot_phase() == BOOT_ADMITTED
}
