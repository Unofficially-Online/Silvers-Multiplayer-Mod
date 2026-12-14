//! The leased guns of pilot_fire and this tick's replayed aim of a slot from pilot_stock's record: what the
//! vtable answers stand on (paim_gun_at, paim_record, paim_asked).
use x4::Address;

use super::c_api;
use super::types::{GUNS, SLOTS};

/// One of our leased guns by its controller: (slot, index in the lease, the gun); None when not ours.
pub fn gun_at(controller: Address) -> Option<(u32, u32, Address)> {
    let mut s = 0;
    while s < c_api::slot_count() && (s as usize) < SLOTS {
        let mut g = 0;
        while c_api::fire_leased(s) && g < c_api::fire_gun_count(s) && (g as usize) < GUNS {
            if c_api::gun_controller(s, g) == controller && !c_api::gun_foreign(s, g) {
                return Some((s + 1, g, c_api::gun_object(s, g)));
            }
            g += 1;
        }
        s += 1;
    }
    None
}

/// The gun of one of our leased controllers, and its slot: the gun NULL when the lease holds none (paim_gun_of).
pub fn gun_of(controller: Address) -> Option<(u32, Address)> {
    gun_at(controller).map(|(slot, _, gun)| (slot, gun))
}

/// The slot of a leased controller of ours whose gun is set (paim_lease_of: the gun non-NULL).
pub fn lease_of(controller: Address) -> Option<u32> {
    gun_of(controller).filter(|(_, gun)| !gun.is_null()).map(|(slot, _)| slot)
}

/// This tick's replayed aim of a slot: the point in its ship's frame and the steering byte (paim_record).
pub fn record(slot: u32) -> Option<([f32; 3], u8)> {
    let now = c_api::issued();
    if slot == 1 {
        let tick = c_api::stock_aim_tick();
        if tick == 0 || tick != now || !c_api::stock_aim_valid() {
            return None;
        }
        return Some((c_api::stock_aim_replay(), c_api::stock_aim_steer()));
    }
    let i = slot - 1;
    let tick = c_api::frame_tick(i);
    if tick == 0 || tick != now || !c_api::frame_has_aim(i) {
        return None;
    }
    Some((c_api::frame_aim(i), c_api::frame_steer(i)))
}

/// A leased controller of ours asked on the frame thread with this tick's aim of its slot: (slot, point,
/// steering) (paim_asked).
pub fn asked(controller: Address) -> Option<(u32, [f32; 3], u8)> {
    if c_api::aim_armed() == 0 || x4::os::thread_id() != c_api::ui_thread() {
        return None;
    }
    let slot = lease_of(controller)?;
    let (p, steer) = record(slot)?;
    Some((slot, p, steer))
}
