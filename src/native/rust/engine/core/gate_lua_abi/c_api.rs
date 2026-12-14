//! The address parser and the UI thread's session settings, shared with the gate.
use x4::CText;
use x4::c::*;

use super::lua_export;

/// The network-order address if all four components passed.
pub fn parse(text: CText) -> Option<u32> {
    let mut address = 0;
    (parse_c(text, &mut address) != 0).then_some(address)
}

x4::c_api! {
    module "core/gate_lua_abi" prefix x4gateluaabi;
    lua {
        lua_relay_host = lua_export::relay_host;
    }
    imports {
        fn parse_c(text: CText, out: *mut u32) -> c_int = "relay_host_parse(text, out)";
        fn used() -> c_int = "used";
        fn address() -> u32 = "relay_address";
        fn set_address(value: u32) = "(relay_address = value)";
    }
}
