//! X4's lock rule (0x7e8a42..0x7e8ae3, paim_lock_ok): yes, unless the target is of the kind the minimum distance
//! applies to, has no aim targets and is nearer than the minimum distance (a NaN distance: no).
use x4::Address;
use x4::data::{component, destructible_definition};

use super::c_api;

/// Whether the lock may hold on `target` for `gun` at the config's minimum distance.
pub fn lock_ok(target: Address, gun: Address, min_distance: f32) -> bool {
    let Some(vtable) = target.read::<Address>().filter(|v| !v.is_null()) else {
        return false;
    };
    let Some(large) = vtable
        .offset(component::proposed::slot::LOCK_MIN_DISTANCE_APPLIES.offset())
        .read::<Address>()
        .filter(|l| !l.is_null())
    else {
        return false;
    };
    if c_api::call_large(large, target) == 0 {
        return true;
    }
    if !c_api::macro_of_set() {
        return false;
    }
    let Some(r#macro) = target.offset(component::MACRO).read::<Address>().filter(|m| !m.is_null()) else {
        return false;
    };
    let data = c_api::macro_of(r#macro);
    if data.is_null() {
        return false;
    }
    let Some(aims) = data.offset(destructible_definition::proposed::AIM_TARGETS).read::<Address>() else {
        return false;
    };
    if !aims.is_null() {
        return true;
    }
    if !c_api::distance_set() {
        return false;
    }
    let Some(now) = c_api::fire_now() else {
        return false;
    };
    c_api::distance(target, gun, now, 2) >= min_distance * min_distance
}
