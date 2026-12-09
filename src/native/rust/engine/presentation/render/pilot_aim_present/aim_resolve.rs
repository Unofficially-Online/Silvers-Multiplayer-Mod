//! X4's aim and lock rules (pilot_aim's) on this client's sample now, X4's lead, and the HUD's lock icon answer.
use x4::c::Opaque;
use x4::data::ffi;
use x4::{Address, image};

use super::c_api;
use super::sample_latch::{fresh, own};
use super::state::STATE;

/// X4's lead of `gun` on `target` in `space` (815330): Some(point) when finite and not zero (paimp_lead).
pub fn lead(gun: Address, target: Address, space: Opaque) -> Option<[f32; 3]> {
    let point = c_api::lead(gun, target, space)?;
    if !point[0].is_finite()
        || !point[1].is_finite()
        || !point[2].is_finite()
        || (point[0] == 0.0 && point[1] == 0.0 && point[2] == 0.0)
    {
        return None;
    }
    Some([point[0], point[1], point[2]])
}

/// X4's aim rules on the sample now for one own gun in `space`: true aiming (`locked`, and the point when `point`
/// is given), false at rest or no fresh sample. Quiet: no simulation counter moves (paimp_aim_now).
pub fn aim_now(
    slot: u32,
    gun: Address,
    space: Opaque,
    mut point: Option<&mut [f32; 3]>,
    locked: &mut bool,
) -> bool {
    let ship = c_api::slot_ship(slot);
    *locked = false;
    if ship.is_null() || gun.is_null() || space.is_null() || !c_api::stock_has_transform() || !fresh() {
        return false;
    }
    let steer = STATE.sample.get().steer;
    if steer & (c_api::STEER_MANUAL | c_api::STEER_ASSIST) == 0 {
        return false;
    }
    let mut aiming = false;
    c_api::set_quiet(true);
    if steer & c_api::STEER_MANUAL != 0 {
        let t = c_api::transform(ship, space);
        let q = c_api::apply(&t, &STATE.sample.get().now);
        if q[0].is_finite() && q[1].is_finite() && q[2].is_finite() {
            aiming = true;
            if let Some(point) = point.as_deref_mut() {
                *point = q;
            }
            let target = if steer & c_api::STEER_ASSIST != 0 {
                c_api::assist_target(slot, gun, false)
            } else {
                Address::NULL
            };
            let mut cone = 0.0f32;
            let mut min_distance = 0.0f32;
            let mut cosine = 0.0f32;
            if !target.is_null()
                && c_api::config(&mut cone, &mut min_distance)
                && c_api::cone(slot, &q, target, gun, space, cone, &mut cosine)
                && c_api::lock_ok(target, gun, min_distance)
            {
                *locked = match point {
                    None => true,
                    Some(point) => lead_into(gun, target, space, point),
                };
            }
        }
    } else {
        // the aim assist alone: the lock on a target in the gun's range
        let target = c_api::assist_target(slot, gun, true);
        let mut cone = 0.0f32;
        let mut min_distance = 0.0f32;
        if !target.is_null()
            && c_api::config(&mut cone, &mut min_distance)
            && c_api::lock_ok(target, gun, min_distance)
            && match point {
                None => true,
                Some(point) => lead_into(gun, target, space, point),
            }
        {
            aiming = true;
            *locked = true;
        }
    }
    c_api::set_quiet(false);
    aiming
}

/// X4's lead into `point` when there is one (C's `paimp_lead(gun, target, space, point)`).
fn lead_into(gun: Address, target: Address, space: Opaque, point: &mut [f32; 3]) -> bool {
    match lead(gun, target, space) {
        Some(at) => {
            *point = at;
            true
        }
        None => false,
    }
}

/// The space the presentation works in: the zone of the slot's player (paimp_space).
pub fn space(slot: u32) -> Opaque {
    let player = c_api::slot_player(slot);
    if player.is_null() || !c_api::stock_has_zone() {
        return Opaque::NULL;
    }
    c_api::player_zone(player)
}

/// Slot 34 at GetAimAssistState for one own gun: X4's lock rule on the sample now; `answered` false leaves
/// X4's answer (paimp_locked_answer).
pub fn locked_answer(controller: Opaque, from: usize, answered: &mut bool) -> u8 {
    *answered = false;
    if !STATE.armed.is_set()
        || from != image::address(ffi::proposed::GET_AIM_ASSIST_STATE_LOCK_RETURN).value()
        || x4::os::thread_id() != c_api::ui_thread()
    {
        return 0;
    }
    let gun = c_api::own_gun(controller);
    if gun.is_null() {
        return 0;
    }
    let slot = own();
    let space = space(slot);
    if space.is_null() || !fresh() {
        STATE.stale.set(STATE.stale.get().wrapping_add(1));
        return 0; // no sample: X4's answer from the simulation's lock
    }
    let mut locked = false;
    aim_now(slot, gun, space, None, &mut locked);
    *answered = true;
    STATE.icons.set(STATE.icons.get().wrapping_add(1));
    if locked {
        STATE.icon_locks.set(STATE.icon_locks.get().wrapping_add(1));
    }
    u8::from(locked)
}
