//! 'native' mode's hooks of X4's input: the cursor steering and the throttle handlers run inside a flight-control
//! window (flight control 1 for the call, 0 after it, also when X4's code raises), or restated with their input
//! side only. A broken precondition fails the session at the next pass.
use x4::Address;
use x4::guard;
use x4::image;

use super::c_api::*;
use super::player_read::window_ok;
use super::refusals_log::async_fail;
use super::types::{FLIGHT, MODE_STOCK};

/// State 0xd ACCELERATE (the other restated key state is DECELERATE).
const ACCELERATE: i32 = x4::data::input_mapping::proposed::STATE_ACCELERATE as i32;

/// Below this a throttle axis or wheel step is at rest (C's `0.0001f`).
const REST: f32 = 0.0001;
/// X4's wheel step scale: one 120th (C's `0.008333334f`).
const WHEEL_SCALE: f32 = 0.008_333_334;

/// X4's flight-control byte set for a window (C's `*flight = v` through PNAT_U8(PNAT_FLIGHT)).
fn set_flight(value: u8) {
    image::store_value_in::<u8>(base(), &FLIGHT, value);
}

/// Runs X4's code inside a flight-control window: counted, flight control 1, then 0 in a finally.
fn in_window(call: impl FnOnce()) {
    set_flight(1);
    count_window();
    guard::finally(call, || set_flight(0));
}

/// pnat_cursor(controller): stock mode hands the cursor to pilot_stock; else X4's cursor and mouse steering, in a
/// window when one may open (without one X4's body runs with flight control 0 and zeroes the steering).
pub fn cursor(controller: Address) {
    if mode() == MODE_STOCK {
        stock_cursor(controller);
        return;
    }
    count_cursor_call();
    if !window_ok() {
        cursor_original(controller);
        return;
    }
    in_window(|| cursor_original(controller));
}

/// pnat_handler_ok: a window may open; otherwise the failure is recorded and the input dropped.
pub fn handler_ok() -> bool {
    if window_ok() {
        return true;
    }
    async_fail(x4::CText::of(c"input_precondition"));
    false
}

/// pnat_state_window(id, active): state 0xf FULLFORWARD, X4's handler in a window.
pub fn state_window(id: i32, active: u8) {
    if !handler_ok() {
        return;
    }
    in_window(|| state_handler(id, active));
}

/// pnat_range_window(id, value): range 4 THROTTLE, X4's handler in a window.
pub fn range_window(id: i32, value: f32) {
    if !handler_ok() {
        return;
    }
    in_window(|| range_handler(id, value));
}

/// pnat_state_accel(id, active): states 0xd ACCELERATE and 0xe DECELERATE: the key flag and the ramp base only
/// (X4's press also resets the occupied ship's engine factors).
pub fn state_accel(id: i32, active: u8) {
    if !handler_ok() || throttle_lock() != 0 {
        return;
    }
    set_base_setpoint(setpoint());
    if id == ACCELERATE {
        set_key_accelerate(active);
    } else {
        set_key_decelerate(active);
    }
    if active == 0 && axis_last().abs() < REST {
        set_hold(-1.0);
    }
}

/// pnat_state_reverse(id, active): state 0x10 FULLREVERSE: the throttle step only, without X4's autopilot stop,
/// highway brake, stop-activity event or engine reset.
pub fn state_reverse(_id: i32, active: u8) {
    if !handler_ok() || throttle_lock() != 0 {
        return;
    }
    if active == 0 {
        if key_reverse() != 0 {
            throttle(-setpoint(), 0, 0, 1);
            set_key_reverse(0);
        }
    } else if key_reverse() == 0 {
        throttle(-1.0 - setpoint(), 0, 0, 1);
        set_key_reverse(1);
    }
}

/// pnat_range_wheel(id, value): range 10 MOUSEWHEEL: X4's throttle step, without its feedback or engine reset.
pub fn range_wheel(_id: i32, value: f32) {
    if !handler_ok() || throttle_lock() != 0 || value.abs() < REST {
        return;
    }
    let config = config_global().read::<usize>().map(Address::new);
    let step = match config {
        Some(config) if !config.is_null() => wheel_step_at(config).read::<f32>(),
        _ => None,
    };
    let Some(step) = step else {
        async_fail(x4::CText::of(c"wheel_config"));
        return;
    };
    set_base_setpoint(setpoint());
    throttle(value * step * WHEEL_SCALE, 1, 1, 0);
}

/// pnat_action_stop(id): action 0x7b STOP: throttle to zero, full stop, match speed off; no SETA cancel, autopilot
/// stop, highway brake or engine call.
pub fn action_stop(_id: i32) {
    if !handler_ok() || throttle_lock() != 0 {
        return;
    }
    throttle(-setpoint(), 0, 1, 0);
    set_full_stop();
    match_reset();
}
