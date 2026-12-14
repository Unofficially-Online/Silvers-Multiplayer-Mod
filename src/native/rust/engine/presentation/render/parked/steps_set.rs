//! Each admitted step's branch (C's park_draws, park_step, park_check): main thread, before the step's FrameTick.
use x4::data::frame;
use x4::{CText, Ordering, require};

use super::branch_set::{site, swap};
use super::session_arm::fail;
use super::state::STATE;
use super::types::{JE, JMP};

/// Whether the step of `tick` shows a picture: one step of every `stride` (0 none).
pub fn draws(stride: u32, tick: u64) -> bool {
    stride != 0 && tick.is_multiple_of(u64::from(stride))
}

/// The branch for the step of `tick` (`extra`: the gate's extra frames are on): true when set; false when a check
/// failed (the gate then stops with STOP_REASON). Unarmed: true, nothing done.
pub fn step(tick: u64, extra: bool) -> bool {
    if STATE.armed.get() == 0 {
        return true;
    }
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if extra {
        return fail(c"extra_frames");
    }
    if STATE.pins_checked.get() == 0 {
        let pinned = require::pin_ok(&frame::proposed::pin::TICK_PRESENT_BLOCK);
        STATE.pins_checked.set(if pinned { 1 } else { -1 });
    }
    if STATE.pins_checked.get() != 1 {
        return fail(c"pins");
    }
    let now = site().load_plain::<u8>();
    if draws(STATE.stride.get(), tick) {
        if STATE.patched.load(Ordering::SeqCst) != 0 {
            if !swap(JMP, JE) {
                return fail(c"site_lost");
            }
            STATE.patched.swap(0, Ordering::SeqCst);
        } else if now != JE {
            return fail(c"site_foreign");
        }
        STATE.drawn.bump();
    } else {
        if STATE.patched.load(Ordering::SeqCst) == 0 {
            // The flag first: a view of the pin taken between the two shows X4's byte either way.
            STATE.patched.swap(1, Ordering::SeqCst);
            if !swap(JE, JMP) {
                STATE.patched.swap(0, Ordering::SeqCst);
                return fail(c"site_foreign");
            }
        } else if now != JMP {
            return fail(c"site_lost");
        }
        STATE.skipped.bump();
    }
    STATE.stage.set(CText::of(c"active"));
    true
}

/// True while nothing failed (or unarmed).
pub fn check() -> bool {
    STATE.armed.get() == 0 || STATE.failures.load(Ordering::SeqCst) == 0
}
