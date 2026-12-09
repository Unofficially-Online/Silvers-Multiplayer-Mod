//! The one set before tick 1: right before a step's frame (tick 1's, or a resumed session's first), under X4's own
//! lock of the clock. Boot, loading and render-only frames run with issued == completed. A refusal leaves the clock
//! alone; the next gate tick stops.
use core::sync::atomic::Ordering::SeqCst;

use x4::data::timer_base;
use x4::sync::X4Lock;
use x4::{CText, gate, image};

use super::c_api;
use super::clock_verify::below;
use super::state::STATE;
use super::types::CLOCK_START;

/// Set X4's clock to the start value once, when this frame is a step's (C: sclock_frame).
pub fn frame() {
    if !STATE.armed.is_set() || STATE.set.is_set() || !gate::active() || gate::tick() <= c_api::completed() {
        return;
    }
    if STATE.failures.load(SeqCst) != 0 {
        return;
    }
    let lock = X4Lock::at(image::address(timer_base::global::LOCK.rva));
    let (before, ok) = lock.plain(|| {
        let before = image::load_value::<f64>(&timer_base::global::UNPAUSED_REAL_TIME);
        let ok = below(before);
        if ok {
            image::store_value(&timer_base::global::UNPAUSED_REAL_TIME, CLOCK_START);
        }
        (before, ok)
    });
    STATE.before_bits.set(before.to_bits());
    if !ok {
        STATE.stage.set(CText::of(c"past_value"));
        STATE.failures.fetch_add(1, SeqCst);
        return;
    }
    STATE.set.set(true);
    STATE.set_tick.set(gate::tick());
    STATE.stage.set(CText::of(c"set"));
}
