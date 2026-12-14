//! Initial mode and stride selection and the two 1024-byte diagnostic rows.
use x4::lua::Lua;
use x4::{float, gate};

use super::c_api::{self, PassRef};
use super::types::{OBSERVE, STRIDE_MAX, SYNC};
use super::{join_apply, sites_install, status_write};

/// Only the exact four- and seven-byte mode names are valid.
fn arm(lua: &mut Lua, pass: PassRef) -> i32 {
    let ok = match lua.text(1) {
        Some(b"sync") => sites_install::arm(pass, SYNC),
        Some(b"observe") => sites_install::arm(pass, OBSERVE),
        _ => false,
    };
    lua.push_flag(ok);
    1
}

/// Select the traffic mode.
pub fn traffic(lua: &mut Lua) -> i32 {
    arm(lua, c_api::traffic())
}

/// Select the region mode.
pub fn region(lua: &mut Lua) -> i32 {
    arm(lua, c_api::region())
}

/// Accept only an integral stride within the supported interval.
pub fn stride(lua: &mut Lua) -> i32 {
    let n = lua.number(1);
    lua.push_flag(
        n.is_finite()
            && (1.0..=f64::from(STRIDE_MAX)).contains(&n)
            && float::floor(n) == n
            && join_apply::arm_stride(float::to_u32_c(n)),
    );
    1
}

/// Let the join start the region pass.
pub fn start(lua: &mut Lua) -> i32 {
    lua.push_flag(join_apply::arm_region());
    1
}

/// Publish the traffic row through the gate's status finalizer.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"mass_traffic_status", &mut [0; 1024], |row| {
        if gate::accept_frame_thread() { status_write::traffic(row) } else { 0 }
    });
    1
}

/// Publish the region row through the gate's status finalizer.
pub fn region_status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"region_pass_status", &mut [0; 1024], |row| {
        if gate::accept_frame_thread() { status_write::region(row) } else { 0 }
    });
    1
}
