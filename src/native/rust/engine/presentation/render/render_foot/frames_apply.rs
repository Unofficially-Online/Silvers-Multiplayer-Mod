//! Display the sampled figures for this render call.
use x4::{CText, math, os};

use super::types::{BACK, FOLLOW, Item, LIFT_MAX, MOVE, Pose, SLOTS};
use super::{banks_apply, c_api, control_arm};

/// Follow the player's horizontal place and add the jump to the figure's own vertical motion.
fn follow(slot: u32, item: &Item, s: f64, drawn: &mut Pose) {
    let t = if item.place_motion.get() != 0 { s } else { 0.0 };
    let heading = item.place.at(2) + t * item.place_d.at(2);
    drawn.t[0] = item.place.at(0) + t * item.place_d.at(0) - BACK * math::sin(heading);
    drawn.t[2] = item.place.at(1) + t * item.place_d.at(1) - BACK * math::cos(heading);
    let mut lift = item.lift.get() + s * item.lift_d.get();
    if lift > LIFT_MAX {
        lift = LIFT_MAX;
    }
    if lift > 0.0 {
        drawn.t[1] += lift;
        c_api::set_drawn_lift(slot, lift as f32);
        c_api::bump_lifted();
        if lift > c_api::lift_max() {
            c_api::set_lift_max(lift);
        }
    }
}

/// Count lift before installation, and movement and following only after a successful swap.
fn draw(slot: u32, following: bool, s: f64) {
    let item = c_api::item(slot);
    let followed = following && item.place_ok.get() != 0;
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
        follow(slot, item, s, &mut drawn);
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
    let following = mode == FOLLOW;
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
        draw(k, following, s);
    }
    if c_api::swap_count() == 0 {
        c_api::set_open(0);
        return false;
    }
    c_api::bump_frames();
    c_api::set_stage(CText::of(c"live"));
    true
}
