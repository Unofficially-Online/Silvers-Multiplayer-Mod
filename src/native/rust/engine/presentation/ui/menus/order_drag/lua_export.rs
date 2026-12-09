//! The Lua methods gate.order_drag_arm() and gate.order_drag(ship, number, component, x, y, z), from the UI replay
//! core on the UI thread.
use x4::float::{to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::{Ordering, math};

use super::c_api;
use super::drag_set::{clear, set};
use super::entry_install::arm;
use super::state::STATE;

/// gate.order_drag_arm(): 1 armed, and the arming step that failed, or "-".
pub fn order_drag_arm(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    lua.push_text(STATE.why.get().bytes().unwrap_or_default());
    2
}

/// The largest whole number a double holds exactly (2^53).
const EXACT: f64 = 9_007_199_254_740_992.0;

/// gate.order_drag(ship, number, component, x, y, z): 1 the order is drawn there from now on, 0 not; with no
/// order it is taken back. Second result: the map's drawings so far.
pub fn order_drag(lua: &mut Lua) -> i32 {
    let (ship, index, at) = (lua.number(1), lua.number(2), lua.number(3));
    let mut place = [0.0f32; 3];
    let mut fine = c_api::accept_ui() != 0;
    for (i, slot) in place.iter_mut().enumerate() {
        let value = lua.number(4 + i as i32);
        if !value.is_finite() || math::fabs(value) > 1e9 {
            fine = false;
        }
        *slot = if fine { value as f32 } else { 0.0 };
    }
    let valid = (1.0..EXACT).contains(&ship)
        && (1.0..EXACT).contains(&at)
        && (0.0..100_000.0).contains(&index)
        && math::floor(index) == index;
    let mut taken = false;
    if fine && valid {
        taken = set(to_u64_c(ship), to_u32_c(index), to_u64_c(at), place);
    } else {
        clear();
    }
    lua.push_flag(taken);
    lua.push_number(STATE.drawn.load(Ordering::Relaxed) as f64);
    2
}
