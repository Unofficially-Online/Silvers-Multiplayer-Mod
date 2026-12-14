//! Build the probe's gate table on every Lua load. The C unit supplies its static callbacks in METHOD
//! order and owns the ten runtime pointers shared by both gate builds and by the Lua bridge.
use core::ffi::CStr;

use x4::c::Opaque;
use x4::lua::{Lua, LuaState};
use x4::{Address, os};

use super::{c_api, verify_check};

mod exports;
mod methods;

/// Windows sends DLL_PROCESS_DETACH for both FreeLibrary and process exit.
const DLL_PROCESS_DETACH: u32 = 0;

/// Store even a missing export. A reload must clear its old pointer before testing for failure.
fn resolve(runtime: Address, name: &CStr, store: extern "C" fn(Opaque)) -> Option<Address> {
    let function = os::export_of(runtime, name);
    store(Opaque::of_value(function.unwrap_or(Address::NULL).value()));
    function
}

/// Use one module handle. At the first failure, leave all later slots exactly as they were.
fn bind_runtime() -> Option<()> {
    let name = (*b"lua51_64.dll\0").map(u16::from);
    let runtime = os::module_handle(&name)?;
    verify_check::select_running();
    resolve(runtime, c"lua_tonumber", c_api::bind_tonumber_c)?;
    resolve(runtime, c"lua_tolstring", c_api::bind_tolstring_c)?;
    resolve(runtime, c"lua_pushnumber", c_api::bind_pushnumber_c)?;
    resolve(runtime, c"lua_pushnil", c_api::bind_pushnil_c)?;
    resolve(runtime, c"lua_pushlstring", c_api::bind_pushlstring_c)?;
    resolve(runtime, c"lua_createtable", c_api::bind_createtable_c)?;
    resolve(runtime, c"lua_setfield", c_api::bind_setfield_c)?;
    resolve(runtime, c"lua_pushcclosure", c_api::bind_pushcclosure_c)?;
    let _ = resolve(runtime, c"lua_rawseti", c_api::bind_rawseti_c);
    let _ = resolve(runtime, c"lua_touserdata", c_api::bind_touserdata_c);
    Some(())
}

/// Return the one table on success, or no Lua values if the runtime or callback list is incomplete.
fn luaopen_x4lan_gate(state: LuaState, callbacks: Opaque, count: usize) -> i32 {
    if callbacks.is_null() || count != methods::NAMES.len() || bind_runtime().is_none() {
        return 0;
    }
    let mut lua = Lua::from_state(state);
    lua.new_table(0, 4);
    for (index, name) in methods::NAMES.iter().enumerate() {
        c_api::push_method_c(state, callbacks, index);
        lua.set_field(-2, name);
    }
    1
}

/// Only process termination leaves an exit note. Every loader notification succeeds.
fn dll_main(reason: u32, reserved: Opaque) -> i32 {
    if reason == DLL_PROCESS_DETACH && !reserved.is_null() {
        c_api::note_process_exit_c();
    }
    1
}
