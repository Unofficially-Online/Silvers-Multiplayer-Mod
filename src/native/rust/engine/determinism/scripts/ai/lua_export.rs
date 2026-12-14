//! The last observed script for the selected fixture, even if its tick has passed.
use x4::lua::Lua;
use x4::{Row, float, gate};

use super::c_api;
use super::state::STATE;

/// gate.ai(actor) returns one AI row or nil.
pub fn ai(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if c_api::installed() == 0 || !gate::on_frame_thread() || c_api::ship_number(actor) == 0 {
        lua.push_nil();
        return 1;
    }
    let sample = &STATE.samples[float::to_u32_c(actor) as usize - 1];
    let mut out = [0; 512];
    let mut row = Row::begin(&mut out);
    row.u64("tick", sample.tick.get()).u64("calls", sample.calls.get());
    let name = sample.script.get();
    let end = name.iter().position(|&b| b == 0).unwrap_or(name.len());
    row.text("script", core::str::from_utf8(&name[..end]).expect("validated AI script"))
        .u64("pc", sample.pc_before.get())
        .u64("next", sample.pc_after.get())
        .hex64("rng_before", sample.rng_before.get())
        .hex64("rng_after", sample.rng_after.get());
    let length = row.length() as usize;
    lua.push_text(&out[..length]);
    1
}
