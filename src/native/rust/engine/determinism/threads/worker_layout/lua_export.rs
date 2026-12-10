//! The gate.worker_layout Lua methods (UI thread): the arm from the probe and the status row (C:
//! lua/worker_layout_lua.h).
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::c_api;
use super::status_write::write_status;
use super::types::{MAX, MIN};

/// The status method's buffer (C's `char out[320]`).
const OUT: usize = 320;

/// gate.worker_layout(W[, P]): 1 armed, 0 refused. P, test only: first lay out as X4 does with P workers.
pub fn worker_layout(lua: &mut Lua) -> i32 {
    let (w, pc) = (lua.number(1), lua.number(2));
    let ok = c_api::accept_ui()
        && isfinite(w)
        && w >= f64::from(MIN)
        && w <= f64::from(MAX)
        && floor(w) == w
        && isfinite(pc)
        && (pc == 0.0 || (pc >= f64::from(MIN) && pc <= f64::from(MAX)))
        && floor(pc) == pc;
    let armed = ok && super::workers_arm::arm(to_u32_c(w), to_u32_c(pc));
    lua.push_flag(armed);
    1
}

/// gate.worker_layout_status(): the WORKER_LAYOUT row through srow_done (an empty text when none).
pub fn worker_layout_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    lua.push_status_text(c"worker_layout_status", &mut out, |row| {
        write_status(row);
        row.length()
    });
    1
}
