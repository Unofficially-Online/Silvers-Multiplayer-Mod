//! Display the sampled figures for this render call.
use x4::{CText, os};

use super::types::{CARRY, EYE, FOLLOW, Item, LIFT_MAX, MOVE, Pose, SLOTS};
use super::{banks_apply, c_api, control_arm};

/// The sampled eye height already includes a jump. Do not add it twice.
fn feet(y: f64, change: f64, fraction: f64) -> f64 {
    y + fraction * change - EYE
}

/// Follow the player's horizontal position and keep a rider at the platform height.
fn follow(slot: u32, item: &Item, s: f64, drawn: &mut Pose, carry: bool) {
    let enabled = c_api::pivot_on() != 0;
    let at = if enabled { c_api::pivot_time() } else { s };
    let (t, turn) = super::pivot::place(item, at, enabled, drawn);
    if enabled {
        c_api::set_pivot_frames(c_api::pivot_frames().wrapping_add(1));
        if turn > c_api::pivot_max() {
            c_api::set_pivot_max(turn);
        }
    }
    let mut lift = item.lift.get() + (if enabled { t } else { s }) * item.lift_d.get();
    if lift > LIFT_MAX {
        lift = LIFT_MAX;
    }
    if carry {
        let height = feet(item.place_y.get(), item.place_dy.get(), t);
        let moved = (height - drawn.t[1]).abs();
        drawn.t[1] = height;
        c_api::bump_carried();
        if moved > c_api::carry_max() {
            c_api::set_carry_max(moved);
        }
    } else if lift > 0.0 {
        drawn.t[1] += lift;
    }
    if lift > 0.0 {
        c_api::set_drawn_lift(slot, lift as f32);
        c_api::bump_lifted();
        if lift > c_api::lift_max() {
            c_api::set_lift_max(lift);
        }
    }
}

/// Count lift before installation, and movement and following only after a successful swap.
fn draw(slot: u32, mode: i32, s: f64) {
    let item = c_api::item(slot);
    let followed = matches!(mode, FOLLOW | CARRY) && item.place_ok.get() != 0;
    if item.valid.get() == 0 || ((item.motion.get() == 0 || s == 0.0) && !followed) {
        return;
    }
    let view = c_api::view_cache(item.object.get(), c_api::bank());
    let Some(block) = banks_apply::current(view, item) else {
        c_api::bump_stale();
        return;
    };
    let start = c_api::pose(&item.pose.get());
    let mut drawn = if item.motion.get() != 0 { c_api::advance(&start, item, s) } else { start };
    if followed {
        follow(slot, item, s, &mut drawn, mode == CARRY);
    }
    let mut shown = item.pose.get();
    c_api::write_pose(&drawn, &mut shown);
    if !banks_apply::install(view, block, &shown) {
        c_api::bump_stale();
        return;
    }
    c_api::bump_swapped();
    c_api::set_drawn(slot, if followed { 2 } else { 1 });
    if followed {
        c_api::bump_followed();
    }
    let moved = s.abs() * c_api::norm(&item.dp.get());
    if moved > c_api::disp_max() {
        c_api::set_disp_max(moved);
    }
}

/// Consume the sample window before any guard. A follow frame can draw even at zero offset.
pub fn enter() -> bool {
    let window = c_api::window();
    c_api::set_window(0);
    c_api::clear_swaps();
    c_api::clear_drawn();
    c_api::clear_lifts();
    let mode = control_arm::now();
    let following = matches!(mode, FOLLOW | CARRY);
    if window == 0
        || (mode != MOVE && !following)
        || c_api::armed() == 0
        || c_api::active_interlocked() == 0
        || c_api::session_active() == 0
        || (c_api::offset() == 0.0 && !following)
    {
        return false;
    }
    if c_api::open() != 0 {
        c_api::bump_nested();
        return control_arm::fail(CText::of(c"nested"));
    }
    let s = c_api::offset();
    c_api::set_open_thread(os::thread_id());
    c_api::set_open(1);
    for k in 1..=SLOTS {
        draw(k, mode, s);
    }
    if c_api::swap_count() == 0 {
        c_api::set_open(0);
        return false;
    }
    c_api::bump_frames();
    c_api::set_stage(CText::of(c"live"));
    true
}

/// Verify interpolation on a moving deck independently of the display swap.
#[cfg(test)]
mod tests {
    use super::{EYE, feet};

    /// Descending, jumping at the bottom and snapping after a move use the sampled player's height.
    #[test]
    fn ride_height() {
        assert!((feet(EYE - 0.3, -0.3, 0.5) + 0.45).abs() < 1e-6);
        assert!((feet(EYE - 2.2 + 0.3, 0.3, 0.0) + 1.9).abs() < 1e-6);
        assert!((feet(EYE + 1.0, 3.2, 0.0) - 1.0).abs() < 1e-6);
    }
}
