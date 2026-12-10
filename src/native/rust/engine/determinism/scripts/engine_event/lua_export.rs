//! gate.engine_event(1): keep the refresh at a handover, after the engine refresh RNG, before the first tick.
use x4::gate;
use x4::lua::Lua;

use super::c_api;

/// gate.engine_event(1): 1 when the site is ours, else 0.
pub fn engine_event(lua: &mut Lua) -> i32 {
    let ok = gate::accept_frame_thread()
        && c_api::engine_rng_installed()
        && gate::tick() == 0
        && lua.number(1) == 1.0
        && c_api::install();
    lua.push_flag(ok);
    1
}
