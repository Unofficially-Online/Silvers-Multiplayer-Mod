//! The session clock (the main thread, every step after the entry check).

use super::c_api::{tick_base, tick_hz};
use super::state::STATE;

/// Adds this step to the session clock: start rate / rate now in millionths of a step, exact integers (C's
/// trate_count).
pub fn count() {
    let hz = tick_hz();
    if hz != 0 {
        let step_units = u64::from(tick_base()).wrapping_mul(1_000_000) / u64::from(hz);
        STATE.units.set(STATE.units.get().wrapping_add(step_units));
    }
}
