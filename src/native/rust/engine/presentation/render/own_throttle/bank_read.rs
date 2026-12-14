//! The bank: X4's throttle words of a slot as own_predict keeps them (slot 1 the canonical bank, slots 2..N their
//! stores), read field by field in C's order; the first failed read ends it, the fields read so far stay.
use x4::data::{options, player, player_controller as controller, player_input as input};
use x4::image;

use super::c_api;
use super::types::Bank;

/// The bank of `slot` into `b` (zeroed first); true when every word was read and the values are usable
/// (othr_bank_get).
pub fn bank_get(slot: u32, b: &mut Bank) -> bool {
    *b = Bank::ZEROED;
    let read = |rva: u32, field: &mut f32| c_api::bank_read_into(slot, rva, field);
    read(input::global::THROTTLE_SETPOINT.rva, &mut b.s)
        && read(input::global::THROTTLE_DESIRED.rva, &mut b.desired)
        && read(controller::global::CONTROLS_THROTTLE_SMOOTHED.rva, &mut b.smoothed)
        && read(controller::global::CONTROLS_THROTTLE_MIN.rva, &mut b.lo)
        && read(controller::global::CONTROLS_THROTTLE_MAX.rva, &mut b.hi)
        && read(controller::global::CONTROLS_LAST_STEP.rva, &mut b.step)
        && c_api::bank_read_into(slot, controller::global::CONTROLS_HOLD_UNTIL.rva, &mut b.hold_until)
        && read(controller::global::CONTROLS_RAMP_BASE.rva, &mut b.m)
        && read(input::global::LINEAR_Z.rva, &mut b.linear_z)
        && read(controller::global::CONTROLS_SMOOTHING_RATE_UP.rva, &mut b.up)
        && read(controller::global::CONTROLS_SMOOTHING_RATE_DOWN.rva, &mut b.down)
        && c_api::bank_read_into(slot, player::global::AUTOPILOT_SHIP_ID.rva, &mut b.autopilot)
        && c_api::bank_read_into(slot, controller::global::INPUT_FLIGHT_CONTROL.rva, &mut b.flight)
        && c_api::bank_read_into(slot, controller::global::BANK_MATCH_SPEED.rva, &mut b.match_speed)
        && c_api::bank_read_into(slot, controller::global::INPUT_FULL_STOP.rva, &mut b.stop)
        && c_api::bank_read_into(slot, player::global::ON_HIGHWAY.rva, &mut b.highway)
        && b.s.is_finite()
        && b.desired.is_finite()
        && b.smoothed.is_finite()
        && b.lo.is_finite()
        && b.hi.is_finite()
        && b.lo <= b.hi
        && b.step.is_finite()
        && b.m.is_finite()
        && b.up.is_finite()
        && b.down.is_finite()
}

/// X4's boost-is-a-toggle option in the image at pilot_native's base (othr_toggle: a guarded byte read).
pub fn toggle() -> bool {
    let base = c_api::image_base();
    !base.is_null()
        && image::address_in(base, options::global::OPTION_TOGGLE_BOOST.rva)
            .read::<u8>()
            .is_some_and(|on| on != 0)
}
