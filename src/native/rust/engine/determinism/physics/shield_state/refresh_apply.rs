//! The refresh at a shared boundary: X4's own shield getter, run at this thread's clock so that its write (a
//! recharged shield becomes full) happens at the same point on every client.
use x4::data::{destructible, shield_group, thread_state};
use x4::{Address, pin_ok, tls};

use super::state::STATE;

/// U::Destructible::GetShieldPercent: (object, time) -> the shield in percent.
type ShieldPercent = extern "C" fn(Address, f64) -> f32;

/// The getter and the two shield-group functions it reaches match their pins (checked once, then remembered).
fn pins_verified() -> bool {
    if !STATE.refresh_verified.is_set() {
        if !pin_ok(&destructible::proposed::pin::GET_SHIELD_PERCENT_HEAD)
            || !pin_ok(&shield_group::proposed::pin::CURRENT_VALUE)
            || !pin_ok(&shield_group::proposed::pin::HELPER_79EF60)
        {
            return false;
        }
        STATE.refresh_verified.set(true);
    }
    true
}

/// Runs X4's getter on `object` at this thread's game time (it writes only once the recharge is complete); true
/// when the thread has a finite, non-negative time and the answer is a percentage (C's two compares kept).
#[allow(clippy::manual_range_contains)]
pub fn refresh(object: Address) -> bool {
    if !pins_verified() {
        return false;
    }
    let block = tls::x4_block();
    if block.is_null() {
        return false;
    }
    let Some(time) = block.offset(thread_state::GAME_TIME).read::<f64>() else { return false };
    if !time.is_finite() || time < 0.0 {
        return false;
    }
    let percent_of = destructible::function::GET_SHIELD_PERCENT.as_c_fn::<ShieldPercent>();
    let percent = percent_of(object, time);
    STATE.refresh_calls.set(STATE.refresh_calls.get().wrapping_add(1));
    percent.is_finite() && percent >= 0.0 && percent <= 100.0
}
