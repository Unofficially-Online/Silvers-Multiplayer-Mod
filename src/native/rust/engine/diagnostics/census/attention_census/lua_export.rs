//! The Lua methods: gate.attention_census(N), gate.attention_census_run(tick), gate.attention_census_row(i).
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api;
use super::{components_count as count, rows_write as rows, status_write as status};

/// Row index past which no row exists (ours).
const ROW_INDEX_LIMIT: f64 = 1_048_576.0;

/// gate.attention_census(N): arm a count every N ticks; 1 when armed.
pub fn attention_census(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() != 0 && count::arm(lua.number(1));
    lua.push_flag(armed);
    1
}

/// gate.attention_census_run(tick): count once and answer the status row; nil when it did not count.
pub fn attention_census_run(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let mut out = [0u8; 512];
    let mut length = 0;
    if c_api::accept_ui() != 0 && math::isfinite(tick) && tick >= 0.0 && count::run(float::to_u64_c(tick)) {
        length = status::status(&mut Row::begin(&mut out));
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.attention_census_row(i): row i of the last count; nil past the end.
pub fn attention_census_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut length = 0;
    if c_api::accept_ui() != 0
        && math::isfinite(index)
        && (0.0..ROW_INDEX_LIMIT).contains(&index)
        && float::floor(index) == index
    {
        length = rows::row(&mut Row::begin(&mut out), float::to_u32_c(index));
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
