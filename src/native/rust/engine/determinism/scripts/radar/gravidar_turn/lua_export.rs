//! The Lua method: gate.gravidar_turn(divisor[, N]) arms the turn before the first admitted frame, divisor 20
//! or 40, N the measurement's period in ticks.
use x4::lua::Lua;
use x4::{float, math};

use super::c_api;
use super::shift_set::arm;
use super::types::{DIVISOR_FORTIETH, DIVISOR_TWENTIETH, EVERY_MAX};

/// gate.gravidar_turn(divisor, every): 1 when armed (or armed alike already), else 0 (C's lua_gravidar_turn).
pub fn gravidar_turn(lua: &mut Lua) -> i32 {
    let divisor = lua.number(1);
    let every = lua.number(2);
    let ok = c_api::accept_ui() != 0
        && (divisor == f64::from(DIVISOR_TWENTIETH) || divisor == f64::from(DIVISOR_FORTIETH))
        && every.is_finite()
        && (0.0..=EVERY_MAX).contains(&every)
        && math::floor(every) == every
        && arm(float::to_u32_c(divisor), float::to_u32_c(every));
    lua.push_flag(ok);
    1
}
