//! The gate.pilot_aim calls: arming, the scripted aim for runs without people, the PILOT_AIM_STATUS row.
use x4::Row;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::state::STATE;
use super::status_write::status;
use super::types::STATUS_TEXT_BYTES;

/// gate.pilot_aim(1[, assist[, source]]): arm (assist 1: the aim assist on the slot's target as well; source 1:
/// the cursor aims only after a mouse fire, as in X4: native_gate_pilot_aim_source). Answers (ok, why).
pub fn pilot_aim(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && lua.number(1) == 1.0 && arm(lua.number(2) == 1.0);
    if ok {
        c_api::set_fire_source(i32::from(lua.number(3) == 1.0));
    }
    lua.push_flag(ok);
    let why = STATE.why.get().bytes().expect("paim_why");
    lua.push_text(why);
    2
}

/// gate.pilot_aim_script(on, x, y, z, fire): 1 a manual aim at the point (with the assist bit as X4's option
/// gives it), 2 the aim assist alone, 3 manual only; on 0 ends it. Answers ok.
pub fn pilot_aim_script(lua: &mut Lua) -> i32 {
    let (on, x, y, z, fire) = (lua.number(1), lua.number(2), lua.number(3), lua.number(4), lua.number(5));
    let ok = c_api::accept_ui() != 0
        && c_api::aim_armed() != 0
        && (on == 0.0
            || ((on == 1.0 || on == 2.0 || on == 3.0) && x.is_finite() && y.is_finite() && z.is_finite()));
    if ok {
        let mode = to_i32_c(on);
        STATE.script_on.set(mode);
        c_api::set_script_fire(i32::from(mode != 0 && fire == 1.0));
        // Narrowed to float as C's (float) casts do.
        STATE.script_point.set([x as f32, y as f32, z as f32]);
    }
    lua.push_flag(ok);
    1
}

/// gate.pilot_aim_status(): the PILOT_AIM_STATUS row (srow_done's text; empty when it failed).
pub fn pilot_aim_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_TEXT_BYTES];
    let n = {
        let mut row = Row::begin(&mut out);
        status(&mut row, STATUS_TEXT_BYTES)
    };
    let mut n = c_api::row_done(&mut out, n);
    if n > STATUS_TEXT_BYTES as i32 - 1 {
        n = STATUS_TEXT_BYTES as i32 - 1;
    }
    lua.push_text(&out[..n.max(0) as usize]);
    1
}
