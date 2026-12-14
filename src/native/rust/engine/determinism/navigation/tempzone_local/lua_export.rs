//! gate.tempzone_local, gate.tempzone_local_status and gate.tempzone_local_course (the probe and the UI replay
//! core call them on the UI thread).
use x4::lua::Lua;
use x4::{Ordering, gate};

use super::entries_install::arm;
use super::state::STATE;
use super::status_write::status_write;

/// gate.tempzone_local(1): after runtime_ids_local, before the load; 1 armed.
pub fn tempzone_local(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && gate::accept_frame_thread() && arm();
    lua.push_flag(armed);
    1
}

/// gate.tempzone_local_status(): the module's counters, or nil.
pub fn tempzone_local_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1280];
    lua.push_status_row(c"tempzone_local_status", &mut out, |row| {
        if gate::accept_frame_thread() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.tempzone_local_course(): how many own GetZoneAt answers handed the sector back, and the last one's sector
/// (a runtime ID).
pub fn tempzone_local_course(lua: &mut Lua) -> i32 {
    let sequence = STATE.course_sequence.load(Ordering::SeqCst);
    lua.push_number(sequence as f64);
    let sector = STATE.course_sector.load(Ordering::SeqCst) as u64;
    lua.push_number(sector as f64);
    2
}
