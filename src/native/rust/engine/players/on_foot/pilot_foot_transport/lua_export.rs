//! The Lua method gate.pilot_foot_place(slot, space): a test reading of a walking player's place in a station (UI
//! thread; read only).
use x4::Address;
use x4::float::to_u32_c;
use x4::guard::{Filter, catch};
use x4::lua::Lua;

use super::c_api;
use super::types::{LAST_SLOT, Matrix};

/// The largest whole number a Lua number holds exactly (2^53).
const LUA_WHOLE_LIMIT: f64 = 9_007_199_254_740_992.0;

/// A whole Lua number (C's `isfinite(x) && floor(x) == x`).
fn whole(x: f64) -> bool {
    x.is_finite() && x4::math::floor(x) == x
}

/// The walking player of slot k: slot 1's own while it walks, else the slot's walking player (null: none).
fn walker(k: u32) -> Address {
    if k == 1 { c_api::p1_walker() } else { c_api::slot_walker(k) }
}

/// The player's transform relative to `space`, None when refused or faulted.
fn place_in(slot: f64, space: f64) -> Option<Matrix> {
    let ok = c_api::accept_ui() != 0
        && c_api::relative_set() != 0
        && whole(slot)
        && slot >= 1.0
        && slot <= f64::from(LAST_SLOT)
        && whole(space)
        && (1.0..LUA_WHOLE_LIMIT).contains(&space);
    if !ok {
        return None;
    }
    let player = walker(to_u32_c(slot));
    let at = c_api::component_of(x4::float::to_u64_c(space));
    let mut now = 0.0;
    if player.is_null() || at.is_null() || c_api::time_set() == 0 || c_api::time_now(&mut now) == 0 {
        return None;
    }
    let mut m = Matrix::identity();
    catch(Filter::AccessViolation, || c_api::relative_to(player, &mut m, now, at)).ok()?;
    Some(m)
}

/// gate.pilot_foot_place(slot, space): x, y, z of that slot's walking player in the component `space`, then the x
/// and z of its forward axis there; nil when refused (lua_pilot_foot_place).
pub fn pilot_foot_place(lua: &mut Lua) -> i32 {
    let (slot, space) = (lua.number(1), lua.number(2));
    let Some(m) = place_in(slot, space).filter(|m| m.m[..3].iter().all(|v| v.is_finite())) else {
        lua.push_nil();
        return 1;
    };
    for v in &m.m[..3] {
        lua.push_number(f64::from(*v));
    }
    if !m.m[12].is_finite() || !m.m[14].is_finite() {
        return 3;
    }
    lua.push_number(f64::from(m.m[12]));
    lua.push_number(f64::from(m.m[14]));
    5
}
