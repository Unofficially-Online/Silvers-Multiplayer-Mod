//! gate.world_hash_shields(mode) and gate.world_hash_shields_status().
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::pins_verify::canonical_pins;
use super::state::STATE;

/// Bytes of the status row buffer (C's `char out[96]`).
const STATUS_BYTES: usize = 96;

/// gate.world_hash_shields('canonical'): the census hashes the canonical form from now on; before the world hash's
/// first capture only (once on, it stays on). 1 when on.
pub fn world_hash_shields(lua: &mut Lua) -> i32 {
    let on = lua.text(1) == Some(b"canonical".as_slice())
        && (STATE.canonical.is_set() || (!c_api::world_hash_scanned() && canonical_pins()));
    if on {
        STATE.canonical.set(true);
    }
    lua.push_flag(on);
    1
}

/// gate.world_hash_shields_status(): mode=canonical|off and the canonical rewrite count.
pub fn world_hash_shields_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row.text("mode", if STATE.canonical.is_set() { "canonical" } else { "off" });
        row.u64("canonical", STATE.canonical_count.get());
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}
