//! The Lua methods gate.mode_tint(activity) and gate.mode_tint_look().
use x4::lua::Lua;
use x4::{Row, math};

use super::status_write;
use super::tint_apply::apply;
use super::types::MODES;

/// gate.mode_tint(activity): this client's own slot's tint, 1 travel, 2 long-range scan, 3 scan, 0 X4's reset;
/// 1 done, 0 refused (a number that is not a whole activity is refused without a count).
pub fn mode_tint(lua: &mut Lua) -> i32 {
    let activity = lua.number(1);
    let done = math::isfinite(activity)
        && math::floor(activity) == activity
        && activity >= 0.0
        && activity < f64::from(MODES)
        && apply(x4::float::to_i32_c(activity));
    lua.push_flag(done);
    1
}

/// gate.mode_tint_look(): the tint as the cockpit reads it and the counts (an empty text when the row is cut).
pub fn mode_tint_look(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let length = {
        let mut row = Row::begin(&mut out);
        status_write::look(&mut row);
        row.end()
    };
    lua.push_text(&out[..usize::try_from(length).unwrap_or(0)]);
    1
}
