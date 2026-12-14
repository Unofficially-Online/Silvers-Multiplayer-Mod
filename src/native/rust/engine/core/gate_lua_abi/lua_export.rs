//! Relay configuration on the UI thread, including a repeated call after UI reload.
use x4::lua::Lua;

use super::c_api;

/// Set the relay before start, then only confirm the current address.
pub fn relay_host(lua: &mut Lua) -> i32 {
    let accepted = match c_api::parse(lua.text_c(1)) {
        None => false,
        Some(address) if c_api::used() != 0 => address == c_api::address(),
        Some(address) => {
            c_api::set_address(address);
            true
        }
    };
    lua.push_flag(accepted);
    1
}
