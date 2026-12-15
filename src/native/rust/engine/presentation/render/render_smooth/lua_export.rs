//! The probe can arm the sampler before the UI thread is known.
use x4::float;
use x4::lua::Lua;

use super::{c_api as c, category, output};

/// Allow only exact zero and one, including when the request repeats the current state.
pub fn arm(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag((on == 0.0 || on == 1.0) && category::arm(i32::from(on == 1.0)));
    1
}

/// Ask for a whole part on the UI thread and return nil on any refusal.
pub fn status(lua: &mut Lua) -> i32 {
    let part = lua.number(1);
    let mut out = [0u8; 1024];
    let answer = if c::accept_ui() != 0
        && (0.0..=f64::from(category::COUNT)).contains(&part)
        && float::floor(part) == part
    {
        output::status(out.as_mut_ptr().cast(), out.len(), float::to_u32_c(part))
    } else {
        0
    };
    let n = c::done(&mut out, answer);
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
