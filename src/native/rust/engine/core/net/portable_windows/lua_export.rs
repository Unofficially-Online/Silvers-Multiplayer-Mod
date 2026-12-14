//! UI controls and immutable published frame bytes for the portable fixture.
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::types::{CAPACITY, TICK_LIMIT};
use super::{c_api as c, config_apply, status_write, x4_needs as game};

/// Accept only finite, integral values in the protocol's range.
fn valid(value: f64, first: u32, last: u32) -> bool {
    isfinite(value) && value >= f64::from(first) && value <= f64::from(last) && floor(value) == value
}

/// Read all three arguments before testing UI ownership.
pub fn config(lua: &mut Lua) -> i32 {
    let ids = lua.text(1);
    let hash = lua.text(2);
    let last = lua.number(3);
    let ok = c::accept_ui() != 0
        && valid(last, 1, TICK_LIMIT)
        && config_apply::configure(ids.unwrap_or_default(), hash.unwrap_or_default(), to_u32_c(last));
    lua.push_flag(ok);
    1
}

/// Read the installed entry words directly on the ready path.
pub fn ready(lua: &mut Lua) -> i32 {
    let ready = c::accept_ui() != 0
        && c::configured.get() != 0
        && c::failures() == 0
        && c::active() != 0
        && c::boot_mode() != 0
        && c::boot_phase() == 0
        && c::issued() == 0
        && c::identity_installed() != 0
        && game::main_word().load_plain::<u64>() == c::patched_word()
        && game::import_word().load_plain::<u64>() == c::identity_word();
    lua.push_flag(ready);
    1
}

/// The selected transport validates the agent and startup interval.
pub fn transport(lua: &mut Lua) -> i32 {
    let agent = lua.text(1);
    let startup = lua.number(2);
    let ok =
        c::accept_ui() != 0 && valid(startup, 1000, 900_000) && c::configure_wire(agent, to_u32_c(startup));
    lua.push_flag(ok);
    1
}

/// Request stop 78 and check restoration only after finish returns.
pub fn cancel(lua: &mut Lua) -> i32 {
    if c::accept_ui() == 0 || c::boot_mode() == 0 || c::used() == 0 {
        lua.push_flag(false);
        return 1;
    }
    c::finish(78);
    let restored = c::active() == 0
        && c::restored() != 0
        && c::dt_restored() != 0
        && c::dt_installed() == 0
        && c::installed() == 0
        && c::identity_installed() == 0
        && c::disconnected() != 0
        && c::draining() == 0;
    lua.push_flag(restored);
    1
}

/// Push nil on a thread refusal or a truncated row.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 640];
    if let Some(length) = status_write::status(&mut out) {
        lua.push_text(&out[..length]);
    } else {
        lua.push_nil();
    }
    1
}

/// Read the count atomically only after checking the requested tick against the limit.
fn published(value: f64) -> Option<&'static [u8]> {
    if c::accept_ui() == 0
        || !isfinite(value)
        || value < 0.0
        || value > f64::from(c::limit.get())
        || floor(value) != value
        || value >= f64::from(c::frame_count())
    {
        return None;
    }
    c::published(to_u32_c(value) as usize)
}

/// Emit the exact number of lower-case hexadecimal digits without a terminator.
pub fn frame(lua: &mut Lua) -> i32 {
    let Some(bytes) = published(lua.number(1)) else {
        lua.push_nil();
        return 1;
    };
    let hex = b"0123456789abcdef";
    let mut out = [0; CAPACITY * 2];
    for (&byte, pair) in bytes.iter().zip(out.chunks_exact_mut(2)) {
        pair[0] = hex[(byte >> 4) as usize];
        pair[1] = hex[(byte & 15) as usize];
    }
    lua.push_text(&out[..bytes.len() * 2]);
    1
}
