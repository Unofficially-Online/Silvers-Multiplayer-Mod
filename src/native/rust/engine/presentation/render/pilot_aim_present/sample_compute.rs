//! The cursor's ray and the sample where the cursor is now (the point keeps its distance).
use x4::math::sqrtf;

use super::c_api;
use super::state::STATE;
use super::types::RAY;

/// X4's ray through the cursor, RAY long, in the slot's ship's frame; `out` untouched when none (paimp_ray).
pub fn ray(slot: u32, out: &mut [f32; 3]) -> bool {
    let ship = c_api::slot_ship(slot);
    let player = if ship.is_null() { x4::Address::NULL } else { c_api::slot_player(slot) };
    if ship.is_null() || player.is_null() || !c_api::stock_has_ray() {
        return false;
    }
    let p = c_api::stock_ray(player, ship);
    if !p[0].is_finite() || !p[1].is_finite() || !p[2].is_finite() {
        return false;
    }
    *out = [p[0], p[1], p[2]];
    true
}

/// One slot 10 call: the sample where the cursor is now (paimp_refresh).
pub fn refresh(slot: u32) {
    let mut ray_now = [0.0f32; 3];
    let sample = STATE.sample.get();
    if sample.ray_ok == 0 || c_api::pstk_focused() == 0 || !ray(slot, &mut ray_now) {
        let mut sample = STATE.sample.get();
        sample.now = sample.point;
        STATE.sample.set(sample);
        return;
    }
    let share = sqrtf(c_api::dot(&sample.point, &sample.point)) / RAY;
    let mut moved = false;
    let mut now = sample.now;
    for i in 0..3 {
        let d = ray_now[i] - sample.ray[i];
        now[i] = sample.point[i] + share * d;
        if d.abs() > RAY * 1e-4 {
            moved = true;
        }
    }
    let mut sample = STATE.sample.get();
    sample.now = now;
    STATE.sample.set(sample);
    if moved {
        STATE.refreshed.set(STATE.refreshed.get().wrapping_add(1));
    }
}
