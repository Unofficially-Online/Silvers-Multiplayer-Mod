//! The Lua stack and the session's C-owned command and blob arrays.
use x4::CText;
use x4::c::*;
use x4::lua::{Lua, LuaState};

use super::lua_export;
use crate::core::net::wire::COMMAND_HEX;

/// Protocol 2 publishes the full eight bytes, including any embedded NUL.
pub fn push_command(lua: &mut Lua, index: u32) {
    let text = command(index);
    lua.push_text(slice(text.as_ptr().cast(), COMMAND_HEX));
}

x4::c_api! {
    module "core/gate_lua_inputs" prefix x4gateluainputs;
    functions {
        fn push_inputs(l: *mut lua_State) = lua_export::push(&mut Lua::from_c(l.cast()));
    }
    imports {
        fn version() -> c_uint = "wire_version";
        fn clients() -> c_uint = "wire_clients";
        fn command(i: c_uint) -> CText = "inputs[i]";
        fn blob(i: c_uint) -> CText = "blob_inputs[i]";
        fn adaptive() -> c_int = "wire_adaptive";
        fn push_adaptive(l: LuaState) = "adapt_push(l)";
        fn window() -> c_uint = "wire_lookahead";
        fn issued() -> u64 = "stats.issued";
    }
}
