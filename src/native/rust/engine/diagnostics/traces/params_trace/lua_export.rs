//! gate.params(ship, n) gives the count or one PARAMS row.
use x4::Row;
use x4::lua::Lua;

use super::state::{Record, STATE};
use super::{c_api, trace};

/// The raw flags precede the parameter words in the probe's text.
fn write(row: &mut Row<'_>, tick: u64, record: &Record) {
    row.u64("tick", tick)
        .hex_u64("source", record.source)
        .int("destination", record.destination)
        .uint("base", record.base)
        .hex64("time", record.time)
        .uint("view", record.view)
        .hex64("rng_before", record.rng_before)
        .hex64("rng_after", record.rng_after)
        .key("flags");
    for byte in record.flags {
        row.append_hex_digits(u32::from(byte), 2);
    }
    row.key("values");
    for value in record.values {
        row.append_hex_digits(value, 8);
    }
}

/// Read the parameters trace of a single ship at the current tick.
pub fn params(lua: &mut Lua) -> i32 {
    trace::export(lua, &STATE.traces, c_api::installed, c_api::ship_number, &mut [0; 768], write)
}
