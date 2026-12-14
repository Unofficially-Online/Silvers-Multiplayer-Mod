//! The probe selects the exact seven-byte mode and asks for a row only from an accepted UI thread.
use x4::lua::Lua;
use x4::{Row, gate};

use super::{environment_arm, status_write};

/// Recognize only the two enabled modes.
pub fn arm(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"default") => environment_arm::DEFAULT,
        Some(b"observe") => environment_arm::OBSERVE,
        _ => environment_arm::OFF,
    };
    lua.push_flag(mode != environment_arm::OFF && environment_arm::arm(mode));
    1
}

/// Push the full row directly or nil without calling the gate's status finalizer.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 512];
    let length =
        if gate::accept_frame_thread() { status_write::status(&mut Row::begin(&mut out)) } else { 0 };
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
