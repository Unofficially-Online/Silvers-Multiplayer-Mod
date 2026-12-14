//! The gate.own_solver* Lua methods (UI thread; tools/dev/native_gate_probe.lua calls them): arming, the drawing
//! switch, the rows and the replay data (C: own_solver_lua.h).
use x4::Row;
use x4::float::{to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::c_api;
use super::hook_arm::arm;
use super::state::STATE;
use super::status_write::{delta_of, delta_text, dump_of, dump_text, frame, frame_ready, status};

/// The largest whole number Lua holds exactly, plus one (2^53).
const LUA_WHOLE: f64 = 9007199254740992.0;

/// A whole number below `limit` (C's osolv_lua_whole).
fn whole(v: f64, limit: f64) -> bool {
    isfinite(v) && floor(v) == v && v >= 0.0 && v < limit
}

/// gate.own_solver(mode): 1, or 0 and the stage that refused.
pub fn own_solver(lua: &mut Lua) -> i32 {
    let mode = lua.text(1);
    let both = mode == Some(b"both".as_slice());
    let draws = both || mode == Some(b"present".as_slice());
    let checks = both || mode == Some(b"observe".as_slice());
    let ok = c_api::accept_ui() != 0 && arm(draws, checks);
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(STATE.stage.get().bytes().expect("osolv_stage"));
    2
}

/// gate.own_solver_near(N): near_solver.h's arming, 1, or 0 and why.
pub fn own_solver_near(lua: &mut Lua) -> i32 {
    let count = lua.number(1);
    let ok = c_api::accept_ui() != 0
        && whole(count, f64::from(c_api::nsolv_ships()) + 1.0)
        && c_api::nsolv_arm(to_u32_c(count)) != 0;
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(c_api::nsolv_stage().bytes().expect("nsolv_stage"));
    2
}

/// gate.own_solver_draw(0 | 1 | -1): this client draws with the solver (1) or with the predictor's own models (0);
/// -1 only asks. Nil when not armed to draw.
pub fn own_solver_draw(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let switches = &STATE.switches;
    if !switches.armed.is_set() || !switches.draws.is_set() || switches.failed.is_set() {
        lua.push_nil();
        return 1;
    }
    if on == 0.0 || on == 1.0 {
        switches.off.set(on == 0.0);
    }
    lua.push_flag(!switches.off.is_set());
    1
}

/// gate.own_solver_frame(tick): this step's row and the near solver's after it, or nil.
pub fn own_solver_frame(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let mut out = [0u8; 7168];
    let mut n = 0usize;
    if c_api::accept_ui() != 0
        && c_api::stats_active() != 0
        && c_api::boot_phase() == 3
        && whole(tick, LUA_WHOLE)
    {
        let tick = to_u64_c(tick);
        if frame_ready(tick) {
            let mut row = Row::begin(&mut out[..2048]);
            frame(tick, &mut row);
            n = usize::try_from(row.end()).unwrap_or(0);
        }
    }
    if n > 0 {
        let m = c_api::near_frame(to_u64_c(tick), &mut out[n..]);
        if m > 0 {
            n += m as usize;
        }
    }
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.own_solver_delta(tick): what an offline replay needs of that step, or nil.
pub fn own_solver_delta(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    STATE.lua.delta.with_mut(|out| {
        let mut n = 0;
        if c_api::accept_ui() != 0 && whole(tick, LUA_WHOLE) {
            let tick = to_u64_c(tick);
            if let Some(d) = delta_of(tick) {
                let mut row = Row::begin(&mut out[..]);
                delta_text(tick, d, &mut row);
                n = usize::try_from(row.end()).unwrap_or(0);
            }
        }
        if n != 0 {
            lua.push_text(&out[..n]);
        } else {
            lua.push_nil();
        }
    });
    1
}

/// gate.own_solver_dump(part): part 0..49 of the solver state after this step's call, or nil.
pub fn own_solver_dump(lua: &mut Lua) -> i32 {
    let part = lua.number(1);
    STATE.lua.dump.with_mut(|out| {
        let mut n = 0;
        if c_api::accept_ui() != 0 && whole(part, 64.0) {
            let part = to_u32_c(part);
            if let Some(state) = dump_of(part, out.len()) {
                let mut row = Row::begin(&mut out[..]);
                dump_text(part, state, &mut row);
                n = usize::try_from(row.length()).unwrap_or(0);
            }
        }
        if n != 0 {
            lua.push_text(&out[..n]);
        } else {
            lua.push_nil();
        }
    });
    1
}

/// gate.own_solver_status(): the own_solver_status row, the near solver's fields appended.
pub fn own_solver_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 4096];
    lua.push_status_row(c"own_solver_status", &mut out, |row| {
        let mut n = 0;
        row.write_part(|rest| {
            if c_api::accept_ui() != 0 {
                let mut own = Row::begin(&mut rest[..3584]);
                status(&mut own);
                n = own.end();
            }
            if n > 0 && c_api::nsolv_installed() != 0 {
                n += c_api::near_status(&mut rest[n as usize..]);
            }
            n
        });
        n
    });
    1
}
