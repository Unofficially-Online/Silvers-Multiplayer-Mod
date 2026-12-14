//! The Lua method gate.memory_status() (diagnostics/lua/mem_count_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::status_write;

/// gate.memory_status(): the MEMORY row, nil when it does not fit (lua_memory_status).
pub fn memory_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 320];
    let process = x4::os::process_memory_ex();
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row, process);
    let n = row.end();
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
