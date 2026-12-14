//! The Lua methods gate.foot_figure_own and gate.foot_figure_status (UI thread).
use x4::float::to_u64_c;
use x4::lua::Lua;

use super::c_api;
use super::figure_arm::own;

/// The largest whole number a Lua number holds exactly (2^53).
const LUA_WHOLE_LIMIT: f64 = 9_007_199_254_740_992.0;
/// The status method's buffer (`char out[160]`).
pub const STATUS_BYTES: usize = 160;

/// gate.foot_figure_own(id): this client's own player's stand-in figure (0: none), not drawn here
/// (lua_foot_figure_own).
pub fn foot_figure_own(lua: &mut Lua) -> i32 {
    let id = lua.number(1);
    let ok = c_api::accept_ui() != 0
        && id.is_finite()
        && (0.0..LUA_WHOLE_LIMIT).contains(&id)
        && x4::math::floor(id) == id
        && own(to_u64_c(id));
    lua.push_flag(ok);
    1
}

/// gate.foot_figure_status(): the figure's row, nil when refused (lua_foot_figure_status).
pub fn foot_figure_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if c_api::accept_ui() != 0 { c_api::status_into(&mut out) } else { 0 };
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
