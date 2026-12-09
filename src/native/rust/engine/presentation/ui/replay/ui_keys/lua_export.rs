//! Lua: gate.ui_key(vk), gate.ui_key_map(code, map), gate.ui_foreground().
use x4::float::{to_i32_c, to_u32_c};
use x4::lua::Lua;
use x4::os;

use super::{focus_latch, keys_read};

/// gate.ui_key(vk): the key's state while the window is in front, 0 behind, nil outside 1..254.
pub fn ui_key(lua: &mut Lua) -> i32 {
    let state = keys_read::key_state(to_i32_c(lua.number(1)));
    if state < 0 {
        lua.push_nil();
    } else {
        lua.push_number(f64::from(state));
    }
    1
}

/// gate.ui_foreground(): 1 while the window is in front; refreshes the cursor's mode when it comes back.
pub fn ui_foreground(lua: &mut Lua) -> i32 {
    let front = keys_read::foreground();
    focus_latch::note(front);
    lua.push_number(if front { 1.0 } else { 0.0 });
    1
}

/// gate.ui_key_map(code, map): the system's key mapping for map 1 or 2, else nil.
pub fn ui_key_map(lua: &mut Lua) -> i32 {
    let code = lua.number(1);
    let map = lua.number(2);
    // C's own comparisons: a NaN code passes them (a range `contains` would refuse it).
    #[allow(clippy::manual_range_contains)]
    let refused = code < 0.0 || code > 65535.0 || (map != 1.0 && map != 2.0);
    if refused {
        lua.push_nil();
        return 1;
    }
    lua.push_number(f64::from(os::map_virtual_key(to_u32_c(code), to_u32_c(map))));
    1
}
