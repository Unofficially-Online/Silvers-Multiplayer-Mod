//! gate.input_times_status(): the INPUT_TIMES row with the fresh cursor's part appended.
use x4::lua::Lua;

use super::c_api::{fresh_status, pilot_delay};
use super::status_write as status;

/// gate.input_times_status(): where an own input's time went since the last call.
pub fn input_times_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 640];
    lua.push_status_row(c"input_times_status", &mut out, |row| {
        let n = status::status(row, pilot_delay());
        if n > 0 {
            row.write_part(fresh_status);
            row.length()
        } else {
            0 // C passes 0 to srow_done when the row did not fit
        }
    });
    1
}
