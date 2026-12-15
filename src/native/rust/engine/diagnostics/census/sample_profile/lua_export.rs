//! The six profiler methods available to the probe.
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::{Row, math};

use super::state::STATE;
use super::{c_api, status_write, threads_follow};

/// Validate the Lua number before converting it to an unsigned index or interval.
fn whole(value: f64, min: f64, max: f64) -> Option<u32> {
    (math::isfinite(value) && (min..=max).contains(&value) && math::floor(value) == value)
        .then(|| to_u32_c(value))
}

/// Start periodic sampling on the calling UI thread.
pub fn profile(lua: &mut Lua) -> i32 {
    let ok = whole(lua.number(1), 1.0, 50.0).is_some_and(|ms| threads_follow::arm(ms, c_api::image_base()));
    lua.push_flag(ok);
    1
}

/// Report status through the shared row length checker, even for a rejected UI call.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"sample_profile_status", &mut [0; 768], |row| {
        if c_api::accept_ui_c() == 0 {
            return 0;
        }
        status_write::status(row);
        row.end()
    });
    1
}

/// Enable spike windows at the requested whole millisecond threshold.
pub fn spike_ms(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    let valid = STATE.armed.get() != 0
        && whole(value, 1.0, 10_000.0).is_some_and(|ms| {
            STATE.spike_us.set(u64::from(ms) * 1000);
            true
        });
    lua.push_flag(valid);
    1
}

/// Push exactly the bytes written or nil when there is no row.
fn push(lua: &mut Lua, out: &[u8], length: i32) -> i32 {
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// Drain at most one completed long step.
pub fn spike(lua: &mut Lua) -> i32 {
    let mut out = [0; 2048];
    let n = if c_api::accept_ui_c() != 0 { status_write::spike(|| Row::begin(&mut out)) } else { 0 };
    push(lua, &out, n)
}

/// Return one mark or ranked sample by zero-based index.
pub fn profile_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0; 192];
    let n = if c_api::accept_ui_c() != 0 {
        whole(index, 0.0, 65_535.0).map_or(0, |i| status_write::profile(i, &mut Row::begin(&mut out)))
    } else {
        0
    };
    push(lua, &out, n)
}

/// Select one of the joined passes for subsequent samples.
pub fn profile_thread(lua: &mut Lua) -> i32 {
    let ok = lua.text(1).is_some_and(|name| name.len() < 16 && threads_follow::select(name));
    lua.push_flag(ok);
    1
}
