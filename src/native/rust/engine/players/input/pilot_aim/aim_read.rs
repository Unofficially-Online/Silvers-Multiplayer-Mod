//! The capture: this client's aim of each capture tick for its slot's record (where its player aims, in the frame
//! of its ship, with X4's manual aim and aim assist decisions); pilot_stock's capture asks it (paim_take).
use x4::data::{input, options, xin_base};
use x4::{Address, image};

use super::assist_resolve::assist_wanted;
use super::c_api;
use super::state::{STATE, count};
use super::track_compute::track;
use super::types::{STEER_ASSIST, STEER_MANUAL};

/// The capturing client's aim of this frame for its slot's record into `aim` and `steer`: 1 sampled, 0 not
/// readable, -1 no focus (paim_take).
pub fn take(slot: u32, aim: &mut [f32; 3], steer: &mut u8) -> i32 {
    if c_api::aim_armed() == 0 {
        return if slot == 1 { c_api::stock_aim_take(aim, steer) } else { 0 };
    }
    let script = STATE.script_on.get();
    if script != 0 {
        *aim = STATE.script_point.get();
        *steer = if script == 2 { STEER_ASSIST } else { 1 | STEER_MANUAL };
        if script == 1 && assist_wanted(true) {
            *steer |= STEER_ASSIST; // as a player with mouse steering
        }
        count(&STATE.counts.samples);
        if *steer & STEER_MANUAL != 0 {
            count(&STATE.counts.manual_samples);
        }
        if *steer & STEER_ASSIST != 0 {
            count(&STATE.counts.assist_samples);
        }
        c_api::note_sample(slot, aim, *steer);
        return 1;
    }
    if !c_api::stock_focused() {
        c_api::count_unfocused();
        return -1;
    }
    // The probe's frame: the slot's presentation scope for the sample.
    let mut resumed = false;
    if slot >= 2 && !c_api::presentation_open() {
        if c_api::presentation_slot() != slot {
            count(&STATE.counts.no_scope);
            return 0;
        }
        resumed = c_api::presentation_resume();
        if !resumed {
            count(&STATE.counts.no_scope);
            return 0;
        }
    }
    let ok = c_api::stock_aim_sample(aim, steer);
    if resumed {
        c_api::presentation_pause();
    }
    if !ok {
        count(&STATE.counts.sample_failures);
        return 0;
    }
    if manual_now() {
        *steer |= STEER_MANUAL;
        count(&STATE.counts.manual_samples);
    }
    if assist_wanted(*steer & 1 != 0) {
        *steer |= STEER_ASSIST;
        count(&STATE.counts.assist_samples);
    }
    // As sampled: the presentation shows it now, the record carries it pilot_delay ticks later.
    c_api::note_sample(slot, aim, *steer);
    if *steer & STEER_MANUAL != 0 {
        track(slot, aim);
    }
    count(&STATE.counts.samples);
    1
}

/// X4's manual aim predicate (PlayerShootController slot 15) restated: the mouse input switch on and the
/// guns at the cursor, by the fire source or X4's "shoot at the cursor" option.
pub fn manual_rule(mouse_input: bool, fire_cursor: bool, force_cursor: bool) -> bool {
    mouse_input && (fire_cursor || force_cursor)
}

/// Manual aim now on this PC: X4's own answer, or (native_gate_pilot_aim_source) the same rule with this PC's
/// own fire source in place of X4's fire-at-cursor byte, which the refused fire states never change.
fn manual_now() -> bool {
    let x4 = c_api::manual_aim_now() != 0;
    if c_api::fire_source() == 0 || STATE.manual_override.get().is_some() {
        return x4;
    }
    let base = c_api::pnat_base();
    let Some(input) = image::address_in(base, input::global::MANAGER.rva).read::<Address>() else {
        return x4;
    };
    if input.is_null() {
        return x4;
    }
    let (Some(mouse), Some(force)) = (
        input.offset(xin_base::proposed::MOUSE_INPUT_SWITCH).read::<u8>(),
        image::address_in(base, options::global::OPTION_FORCE_SHOOT_AT_CURSOR.rva).read::<u8>(),
    ) else {
        return x4;
    };
    let own = manual_rule(mouse != 0, c_api::own_fire_cursor() != 0, force != 0);
    if own != x4 {
        c_api::count_fire_differs();
    }
    own
}

#[cfg(test)]
/// The manual aim rule.
mod tests {
    use super::manual_rule;

    /// The cursor aims only with the mouse input on and the fire source (or X4's option) at the cursor.
    #[test]
    fn cursor_aim_needs_the_mouse_and_a_cursor_source() {
        assert!(manual_rule(true, true, false));
        assert!(manual_rule(true, false, true));
        assert!(!manual_rule(true, false, false));
        assert!(!manual_rule(false, true, true));
    }
}
