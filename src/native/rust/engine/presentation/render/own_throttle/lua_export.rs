//! The Lua methods gate.own_throttle_arm, _frame, _speed and _status (UI thread).
use x4::CText;
use x4::float::floor;
use x4::lua::Lua;

use super::c_api::{self, FRAME_ROW_BYTES, STATUS_BYTES};
use super::module_arm::arm;
use super::module_restore::restore;
use super::speed_resolve::speed;

/// The first tick past a double's whole numbers (2^53).
const TICK_LIMIT: f64 = 9007199254740992.0;

/// Pushes `why`'s text as C's pushlstring(why, strlen(why)).
fn push_why(lua: &mut Lua, why: CText) {
    lua.push_text(why.bytes().expect("why"));
}

/// gate.own_throttle_arm(rows, motion): arms and installs GetPlayerSpeed's hook; 1, or 0 and why
/// (lua_own_throttle_arm).
pub fn own_throttle_arm(lua: &mut Lua) -> i32 {
    let rows = lua.number(1);
    let motion = lua.number(2);
    let mut why = CText::of(c"ui");
    let mut ok = false;
    if !(rows.is_finite()
        && floor(rows) == rows
        && (0.0..=3600.0).contains(&rows)
        && (motion == 0.0 || motion == 1.0))
    {
        why = CText::of(c"range");
    } else if c_api::accept_ui() != 0 {
        ok = arm(x4::float::to_u32_c(rows), x4::float::to_i32_c(motion), &mut why);
        if ok && c_api::hook_install(&mut why) == 0 {
            restore();
            ok = false;
        }
    }
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    push_why(lua, why);
    2
}

/// gate.own_throttle_frame(tick): the row when one is due, else nil and '-' or why (lua_own_throttle_frame).
pub fn own_throttle_frame(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let mut out = [0u8; FRAME_ROW_BYTES];
    let mut why = CText::of(c"ui");
    let mut n = -1;
    if c_api::accept_ui() != 0
        && c_api::stats_active() != 0
        && c_api::boot_phase() == 3
        && tick.is_finite()
        && floor(tick) == tick
        && (1.0..TICK_LIMIT).contains(&tick)
    {
        n = c_api::frame_into(x4::float::to_u64_c(tick), &mut out, &mut why);
    }
    if n > 0 {
        lua.push_text(&out[..n as usize]);
        return 1;
    }
    lua.push_nil();
    push_why(lua, why);
    2
}

/// gate.own_throttle_speed(...): GetPlayerSpeed's first five answers as the HUD shows them
/// (lua_own_throttle_speed).
pub fn own_throttle_speed(lua: &mut Lua) -> i32 {
    let input: [f64; 5] = core::array::from_fn(|i| lua.number(i as i32 + 1));
    let mut out = input;
    if c_api::accept_ui() != 0 {
        speed(&input, &mut out);
    }
    for value in out {
        lua.push_number(value);
    }
    5
}

/// gate.own_throttle_status(): the OWN_THROTTLE_STATUS row, nil when none (lua_own_throttle_status).
pub fn own_throttle_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    if n > 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
