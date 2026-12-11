//! Arming on the UI thread before the first admitted frame, with the serial pathing join on (the cursor must not
//! move while the MoveWorker reads): the pin, X4's block, ours, then the switch (C: pbud_arm).
use x4::data::pathing_manager::proposed::pin::UPDATE_BATCH_CLOCK_BLOCK_WHOLE;
use x4::os::thread_id;
use x4::{CText, Ordering, pin_ok};

use super::block_encode::encode;
use super::block_write::switch;
use super::c_api;
use super::state::STATE;
use super::types::{MAX, SIZE, block_at, to_next_agent, to_turn_cheap};

/// Refused at `why`; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// The gate's state allows arming now: active, booted, no frame issued, the UI thread, serial pathing on.
fn state_allows() -> bool {
    c_api::stats_active() != 0
        && c_api::boot_mode() != 0
        && c_api::boot_phase() == 0
        && c_api::stats_issued() == 0
        && thread_id() == c_api::ui_thread()
        && c_api::path_installed() != 0
        && c_api::path_options() & 1 != 0
}

/// The block to ours for `n` full updates per batch and pass; true armed (an armed module answers whether the gate
/// is active and `n` is the armed one).
pub fn arm(n: u32) -> bool {
    if STATE.installed.is_set() {
        return c_api::stats_active() != 0 && n == STATE.n.get();
    }
    if n == 0 || n > MAX || !state_allows() {
        return refuse(c"state");
    }
    if !pin_ok(&UPDATE_BATCH_CLOCK_BLOCK_WHOLE) {
        return refuse(c"pins");
    }
    let original = block_at().load_plain::<[u8; SIZE]>(); // raw, just pinned
    STATE.original.set(original);
    let ours = encode(n, to_next_agent(), to_turn_cheap());
    STATE.ours.set(ours);
    STATE.any.store(1, Ordering::SeqCst);
    if !switch(&original, &ours) {
        STATE.any.store(0, Ordering::SeqCst);
        return refuse(c"busy");
    }
    STATE.n.set(n);
    STATE.failures.store(0, Ordering::SeqCst);
    STATE.restored.set(false);
    STATE.installed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
