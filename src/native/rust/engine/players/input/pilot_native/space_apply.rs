//! (3) The SPACE context callback, swapped into the input object's callback vector: while live the input side of
//! X4's SPACE callback and of its two Steering tails, in X4's order; flight control and motion stay untouched.
use x4::CText;

use super::c_api::*;
use super::read_input;
use super::refusals_log::async_fail;
use super::types::MODE_STOCK;

/// X4's SPACE input context (the only one its callback handles).
const CONTEXT_SPACE: i32 = 8;
/// The steering timers' lead after SPACE leaves, seconds (C's `now + 0.5`).
const LEAVE_LEAD: f64 = 0.5;
/// X4's five steering timers.
const TIMERS: u32 = 5;

/// pnat_space(context, active).
pub fn apply(context: i32, active: u8) {
    if context != CONTEXT_SPACE {
        return; // X4's callback handles SPACE only
    }
    if !super::player_read::is_live() {
        space_original(context, active);
        return;
    }
    if mode() == MODE_STOCK {
        stock_space(active);
        return;
    }
    let input = read_input().filter(|input| !input.is_null());
    let Some(input) = input else {
        async_fail(CText::of(c"space_input"));
        return;
    };
    let Some(now) = thread_time() else {
        async_fail(CText::of(c"space_input"));
        return;
    };
    if active != 0 {
        enter(input, now);
    } else {
        leave(input, now);
    }
    refresh(x4::c::c_char::from(!controller_for_key().is_null()));
}

/// SPACE entered: the steering timers led, the saved mouse steering back when X4 keeps it, flight input on.
fn enter(input: x4::Address, now: f64) {
    let lead = steering_lead();
    for i in 0..TIMERS {
        set_steering_timer(i, now + lead);
    }
    if mouse_switch(input) != 0 {
        let options = options_global().read::<usize>().map(x4::Address::new);
        if options
            .filter(|options| !options.is_null())
            .is_some_and(|options| persistent_steering(options) != 0)
        {
            steer_mode(input, steer_saved() as x4::c::c_char);
            steer_direct(input, direct_saved() as x4::c::c_char);
        }
        set_steer_saved(0);
        set_direct_saved(0);
    }
    set_space_flag(input, 1);
    set_flight_input_on(input, 1);
    count_space_on();
}

/// SPACE left: mouse steering and direct steering saved and stopped, the steering words cleared, flight input off,
/// the fire latches cleared.
fn leave(input: x4::Address, now: f64) {
    let was = steering_on(input);
    set_steer_saved(was);
    if was != 0 {
        set_steering_on(input, 0);
        let cursor = cursor_object(input);
        if !cursor.is_null() {
            cursor_steering_off(cursor);
        }
    }
    let was = direct_on(input);
    set_direct_saved(was);
    if was != 0 {
        set_direct_on(input, 0);
        steer_reset(input);
        let cursor = cursor_object(input);
        if !cursor.is_null() {
            cursor_direct_off(cursor);
        }
    }
    clear_steering_words();
    set_space_flag(input, 0);
    for i in 0..TIMERS {
        set_steering_timer(i, now + LEAVE_LEAD);
    }
    set_flight_input_on(input, 0);
    clear_fire_held();
    count_space_off();
}
