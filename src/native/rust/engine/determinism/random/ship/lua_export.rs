//! gate.ship(actor), gate.actor_rng_ml() and gate.actor_rng_ml_status().
use x4::float::to_u64_c;
use x4::lua::Lua;
use x4::{Row, gate};

use super::c_api;
use super::slots_install::ml_arm;
use super::state::STATE;
use super::status_write::{ml_status_write, sample_write};

/// gate.ship(actor): a fixture ship's Move calls and its RNG word before and after, or nil.
pub fn ship(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if STATE.installed.get() == 0 || !gate::on_frame_thread() || !c_api::actor_number_is_ship(actor) {
        lua.push_nil();
        return 1;
    }
    let mut out = [0u8; 256];
    let n = {
        let mut row = Row::begin(&mut out);
        sample_write(to_u64_c(actor) as usize - 1, &mut row);
        row.length()
    };
    lua.push_text(&out[..n as usize]);
    1
}

/// gate.actor_rng_ml(): the medium and large Moves in the all-ship scope too; after gate.actor_rng_all().
pub fn actor_rng_ml(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() && ml_arm());
    1
}

/// gate.actor_rng_ml_status(): the ACTOR_RNG_ML row through srow_done, or nil (C's 256-byte buffer).
pub fn actor_rng_ml_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let ui = c_api::accept_ui();
    let n = c_api::status_done(&mut out, ui, |row| {
        ml_status_write(row);
        row.end()
    });
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
