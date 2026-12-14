//! Lua: gate.agent, a fixture ship's last Agent update as the AGENT row (C's lua/agent_lua.h). The probe
//! calls it on the UI thread every traced tick with native_gate_agent_diag.
use x4::lua::Lua;
use x4::{Row, float, gate};

use super::c_api;
use super::state::STATE;
use super::types::Sample;

/// The AGENT row of `sample`.
fn sample_status(row: &mut Row, sample: &Sample) {
    row.u64("tick", sample.tick.get())
        .u64("calls", sample.calls.get())
        .u64("cheap", sample.cheap.get())
        .u64("applied_cheap", sample.applied_cheap.get())
        .hex_digits("dt", sample.dt.get(), 8)
        .hex64("time", sample.time.get())
        .hex64("rng_before", sample.rng_before.get())
        .hex64("rng_after", sample.rng_after.get())
        .hex64("tls_time", sample.tls_time.get())
        .uint("tls_view", sample.tls_view.get());
    row.key("before");
    for word in sample.limits_before.get() {
        row.append_hex_digits(word, 8);
    }
    row.key("after");
    for word in sample.limits_after.get() {
        row.append_hex_digits(word, 8);
    }
}

/// gate.agent(actor): fixture ship actor's last Agent update; nil when not installed, off the UI thread or
/// not a ship actor.
pub fn agent(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if !STATE.patch.installed.is_set() || !gate::on_frame_thread() || c_api::ship_number(actor) == 0 {
        lua.push_nil();
        return 1;
    }
    let sample = &STATE.samples[float::to_u32_c(actor) as usize - 1];
    let mut out = [0u8; 1024];
    let length = {
        let mut row = Row::begin(&mut out);
        sample_status(&mut row, sample);
        row.length()
    };
    // C pushes status_length bytes; the row never reaches the buffer's size (at most about 560 bytes).
    let length = usize::try_from(length).unwrap_or(0).min(out.len());
    lua.push_text(&out[..length]);
    1
}
