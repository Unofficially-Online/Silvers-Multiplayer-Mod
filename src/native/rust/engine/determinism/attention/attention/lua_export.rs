//! Lua: gate.attention_all, gate.attention_all_status and gate.attention (C's lua/attention_lua.h).
use x4::lua::Lua;
use x4::{Row, float, gate};

use super::c_api;
use super::state::STATE;
use super::{objects_arm, status_write};

/// gate.attention_all(): arm every object with a portable key before the first admitted frame.
pub fn attention_all(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(objects_arm::arm()));
    1
}

/// gate.attention_all_status(): the ATTENTION_ALL row, or nil.
pub fn attention_all_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    lua.push_status_row(c"attention_all_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status_write::objects_status(row);
        row.end()
    });
    1
}

/// gate.attention(actor): a fixture ship actor's last refresh sample, UI thread only; nil otherwise.
pub fn attention(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if !STATE.entry.installed.is_set()
        || !gate::on_frame_thread()
        || !actor.is_finite()
        || c_api::actor_is_ship(actor) == 0
    {
        lua.push_nil();
        return 1;
    }
    let sample = &STATE.fixture.samples[float::to_u32_c(actor) as usize - 1];
    let mut out = [0u8; 384];
    let length = {
        let mut row = Row::begin(&mut out);
        status_write::sample_status(&mut row, sample);
        row.length()
    };
    // C pushes status_length bytes; the row never reaches the buffer's size (at most about 270 bytes).
    let length = usize::try_from(length).unwrap_or(0).min(out.len());
    lua.push_text(&out[..length]);
    1
}
