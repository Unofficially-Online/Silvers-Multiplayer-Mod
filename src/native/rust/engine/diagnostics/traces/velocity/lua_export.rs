//! gate.velocity(ship, n) gives the count or one VELOCITY row.
use x4::Row;
use x4::lua::Lua;

use super::state::{Record, STATE};
use super::{c_api, trace};

/// The velocity vectors are words in memory order, each with eight hex digits.
fn write(row: &mut Row<'_>, tick: u64, record: &Record) {
    row.u64("tick", tick).hex_u64("source", record.source).hex64("time", record.time);
    for (name, words) in [("input", &record.input), ("before", &record.before), ("after", &record.after)] {
        row.key(name);
        for &word in words {
            row.append_hex_digits(word, 8);
        }
    }
}

/// Read a single ship's trace for the current tick.
pub fn velocity(lua: &mut Lua) -> i32 {
    trace::export(lua, &STATE.traces, c_api::installed, c_api::ship_number, &mut [0; 512], write)
}
