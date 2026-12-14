//! The two named draws X4 calls through our vtable entries: the effect draw (with the fx clock diagnostic's count)
//! and the glow flicker, each on the frame's display time for the call.
use x4::Address;

use super::state::STATE;
use super::types::{SITE_EFFECT, SITE_GLOW};
use super::{c_api, calls_set};

/// The effect's draw: the display clock's time for the call, the diagnostic's count when armed, then X4's draw
/// (C's fxc_draw_counter).
pub fn effect(object: Address, a2: u64, a3: u64, a4: f32, a5: f32, a6: u64) {
    let given = calls_set::enter(SITE_EFFECT);
    if STATE.fx_armed.get() != 0 {
        c_api::draw_note(object);
    }
    c_api::draw_original(object, a2, a3, a4, a5, a6);
    if let Some((slot, saved)) = given {
        calls_set::leave(slot, saved);
    }
}

/// X4's glow flicker draw on the frame's display time (C's dclk_glow_wrapper): its answer.
pub fn glow(object: Address, out: Address, t: f64) -> Address {
    let given = calls_set::enter(SITE_GLOW);
    let answer = c_api::glow_original(object, out, t);
    if let Some((slot, saved)) = given {
        calls_set::leave(slot, saved);
    }
    answer
}
