//! Lua methods for the pending pass.
use x4::gate;
use x4::lua::Lua;

use super::{sites_install, status_write};

/// Enable both redirects after the pilot modules have initialized the image.
pub fn arm(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && gate::accept_frame_thread() && sites_install::arm();
    lua.push_flag(armed);
    1
}

/// Return the row as a string, empty on failure.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_text(c"zone_pending_status", &mut [0; 1024], status_write::status);
    1
}
