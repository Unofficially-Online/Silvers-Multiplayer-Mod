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

/// Read the previous clock and zero it while holding the engine lock at the main menu.
pub fn reset(used: bool) -> f64 {
    if used || gate::active() || STATE.armed.is_set() || !super::pins_verify::pins() {
        return -1.0;
    }
    let lock = X4Lock::at(image::address(timer_base::global::LOCK.rva));
    let before = lock.plain(|| {
        let value = image::load_value::<f64>(&timer_base::global::UNPAUSED_REAL_TIME);
        image::store_value(&timer_base::global::UNPAUSED_REAL_TIME, 0.0_f64);
        value
    });
    previous(before)
}

/// A non-finite previous value reports failure even though the clock has been cleared.
fn previous(value: f64) -> f64 {
    if value.is_finite() { value } else { -1.0 }
}

/// Check refusal and the returned value for each reset outcome.
#[test]
fn reset_result() {
    assert_eq!(previous(65659.5), 65659.5);
    assert_eq!(previous(f64::NAN), -1.0);
    assert_eq!(previous(f64::INFINITY), -1.0);
}
