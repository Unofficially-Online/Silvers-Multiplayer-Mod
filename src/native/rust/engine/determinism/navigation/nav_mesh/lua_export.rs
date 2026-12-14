//! Arming, input agreement, save coordination and diagnostics on the UI thread.
use x4::Row;
use x4::float::{to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::math::floor;

use super::types::{ASYNC, CLIENTS, OBSERVE, REPORT_BYTES, SYNC};
use super::{
    agreement, c_api as c, mesh_arm, receipt_update, rows_write, status_write, watch_install, watch_rows,
};

/// Read all four strings before checking them. A refused release can leave a new model or pose in place.
fn configure(lua: &Lua) -> bool {
    let name = lua.text(1);
    let model = lua.text(2);
    let pose = lua.text(3);
    let release = lua.text(4);
    let mode = match name {
        Some(b"observe") => OBSERVE,
        Some(b"sync") => SYNC,
        Some(b"async") => ASYNC,
        _ => return false,
    };
    let sim = match pose {
        Some(b"sim") if mode != OBSERVE => true,
        Some(b"stock") | None => false,
        _ => return false,
    };
    if let Some(bytes) = model
        && (mode != ASYNC || !mesh_arm::set_model(bytes))
    {
        return false;
    }
    if !mesh_arm::set_pose(sim) {
        return false;
    }
    let agreed = match release {
        Some(b"agreed") if mode == ASYNC => true,
        Some(b"model") | None => false,
        _ => return false,
    };
    mesh_arm::set_release(agreed) && mesh_arm::arm(mode)
}

/// Request the configured mesh mode before the first admitted frame.
pub fn arm(lua: &mut Lua) -> i32 {
    let armed = configure(lua);
    lua.push_flag(armed);
    1
}

/// Inject an integral wall-clock delay for testing a slow worker.
pub fn slow(lua: &mut Lua) -> i32 {
    let ms = lua.number(1);
    let ok = c::accept_ui() != 0 && ms.is_finite() && (0.0..=600000.0).contains(&ms) && floor(ms) == ms;
    if ok {
        c::set_slow(to_u32_c(ms) as i32);
    }
    lua.push_flag(ok);
    1
}

/// Counted output uses nil for an absent row, an empty report or a refused operation.
fn push(lua: &mut Lua, out: &[u8], n: i32) -> i32 {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// Report the completed take waiting for agreement.
pub fn report(lua: &mut Lua) -> i32 {
    let mut out = [0; 2 * REPORT_BYTES + 1];
    let n = if c::accept_ui() != 0 { agreement::report(&mut out) } else { 0 };
    push(lua, &out, n)
}

/// Admit every client's report, using the octree's presence mask at the proposal tick.
pub fn agree(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let clients = lua.number(2);
    let payloads = lua.text_c(3);
    let mut out = [0; 32];
    let n = if c::accept_ui() != 0
        && tick.is_finite()
        && tick >= 0.0
        && floor(tick) == tick
        && clients.is_finite()
        && floor(clients) == clients
        && (1.0..=f64::from(CLIENTS)).contains(&clients)
        && clients == f64::from(c::clients())
    {
        let tick = to_u64_c(tick);
        let clients = to_u32_c(clients);
        agreement::agree(tick, clients, payloads, c::silent_slots(clients, tick), &mut out)
    } else {
        0
    };
    push(lua, &out, n)
}

/// Enable request and geometry diagnostics.
pub fn watch(lua: &mut Lua) -> i32 {
    lua.push_flag(c::accept_ui() != 0 && watch_install::arm());
    1
}

/// Request a hot-join save window. The window routine performs its own admission checks.
pub fn window(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let valid = tick.is_finite() && floor(tick) == tick && (1.0..=1e9).contains(&tick);
    lua.push_flag(valid && receipt_update::window(to_u64_c(tick)));
    1
}

/// Complete status accounting even when UI access was refused.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 8192];
    lua.push_status_row(c"nav_mesh_status", &mut out, |row| {
        if c::accept_ui() == 0 {
            return 0;
        }
        rows_write::locked(|| status_write::write(row));
        row.end()
    });
    1
}

/// Supply the declared mesh receipt when the current mode has one.
pub fn frame(lua: &mut Lua) -> i32 {
    let mut out = [0; 64];
    let n = if c::accept_ui() != 0 { receipt_update::frame(&mut out) } else { 0 };
    push(lua, &out, n)
}

/// An absolute ring index must be exactly representable as a Lua integer.
fn row(lua: &mut Lua, write: impl FnOnce(u64, &mut [u8]) -> i32) -> i32 {
    let index = lua.number(1);
    let mut out = [0; 512];
    let n = if c::accept_ui() != 0
        && index.is_finite()
        && (0.0..9007199254740992.0).contains(&index)
        && floor(index) == index
    {
        write(to_u64_c(index), &mut out)
    } else {
        0
    };
    push(lua, &out, n)
}

/// A finished mesh build.
pub fn build(lua: &mut Lua) -> i32 {
    row(lua, |i, out| rows_write::build(i, || Row::begin(out)))
}

/// A watched mesh request.
pub fn request(lua: &mut Lua) -> i32 {
    row(lua, watch_rows::request)
}

/// Geometry recorded during a watched gather.
pub fn geometry(lua: &mut Lua) -> i32 {
    row(lua, watch_rows::geometry)
}
