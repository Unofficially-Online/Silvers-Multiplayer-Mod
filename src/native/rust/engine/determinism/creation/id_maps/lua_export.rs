//! The Lua probe arms the shared allocator reset and reads its last result.
use x4::lua::Lua;

use super::c_api;

/// The UI guard and the loader share one arming flag for the next world.
pub fn arm(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::arm_c() != 0);
    1
}

/// A failed status row is nil, as it is in the C probe.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let n = c_api::status_c(c"id_maps_status".as_ptr(), out.as_mut_ptr().cast(), out.len());
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
