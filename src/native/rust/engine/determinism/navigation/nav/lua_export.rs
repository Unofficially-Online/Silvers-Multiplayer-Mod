//! gate.nav(actor): a fixture ship's last navigation upkeep, the NAV row.
use x4::Row;
use x4::float::to_u32_c;
use x4::lua::Lua;

use super::c_api;
use super::state::STATE;

/// gate.nav(actor): the NAV row of fixture ship `actor`; nil when not installed, off the UI thread or not a ship.
pub fn nav(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if STATE.installed.get() == 0 || !x4::gate::on_frame_thread() || !c_api::actor_number_is_ship(actor) {
        lua.push_nil();
        return 1;
    }
    let sample = &STATE.samples[to_u32_c(actor).wrapping_sub(1) as usize];
    let mut out = [0u8; 512];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", sample.tick.get())
            .u64("calls", sample.calls.get())
            .hex64("time", sample.time.get())
            .hex64("deadline_before", sample.deadline_before.get())
            .hex64("deadline_after", sample.deadline_after.get())
            .uint("initialized", sample.initialized.get())
            .hex64("rng_before", sample.rng_before.get())
            .hex64("rng_after", sample.rng_after.get());
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}
