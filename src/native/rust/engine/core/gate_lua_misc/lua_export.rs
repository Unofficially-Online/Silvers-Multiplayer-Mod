//! Small UI methods and their exact Lua result counts.
use x4::lua::Lua;
use x4::os;

use super::c_api;

/// Configure the tick rate and pacing, or check them after start.
pub fn tick_rate(lua: &mut Lua) -> i32 {
    let result = c_api::configure(lua.number(1), lua.number(2), c_api::used());
    lua.push_number(f64::from(result));
    1
}

/// The current performance counter in microseconds, with the multiplication before the division.
pub fn qpc_us(lua: &mut Lua) -> i32 {
    let now = os::performance_counter();
    let frequency = os::performance_frequency();
    lua.push_number(if frequency == 0 { 0.0 } else { now as f64 * 1e6 / frequency as f64 });
    1
}

/// The running build and the mapping misses in both directions, in probe order.
pub fn build(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(c_api::build_number()));
    lua.push_text(c_api::build_name().bytes().expect("x4_build: name"));
    lua.push_number(f64::from(c_api::unmapped()));
    lua.push_number(f64::from(c_api::first()));
    lua.push_number(f64::from(c_api::reverse()));
    lua.push_number(f64::from(c_api::reverse_first()));
    let mut sites = [0u8; 256];
    let seen = c_api::foreign_status(sites.as_mut_ptr().cast(), sites.len());
    lua.push_number(f64::from(seen));
    let end = sites.iter().position(|&b| b == 0).unwrap_or(sites.len());
    lua.push_text(&sites[..end]);
    8
}

/// Push exactly the 64 hex digits or nil for a missing argument or failed digest.
pub fn sha256(lua: &mut Lua) -> i32 {
    let mut out = [0; 65];
    if lua.text(1).is_some_and(|data| c_api::digest(data, &mut out)) {
        lua.push_text(&out[..64]);
    } else {
        lua.push_nil();
    }
    1
}

/// Only the admitted UI thread may request the timing row.
pub fn frame_timing(lua: &mut Lua) -> i32 {
    let mut out = [0; 1024];
    let length = if c_api::accept_ui() != 0 { c_api::frame_timing(&mut out) } else { 0 };
    if length == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..length]);
    }
    1
}
