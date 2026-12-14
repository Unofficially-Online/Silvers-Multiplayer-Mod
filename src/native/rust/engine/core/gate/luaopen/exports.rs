//! Prefixed Rust entries for the gate's two DLL forwarders. The C unit keeps the external Windows ABI.
use x4::c::Opaque;
use x4::lua::LuaState;

x4::c_api_function! {
    [] x4gate luaopen_x4lan_gate(state: LuaState, callbacks: Opaque, count: usize) -> i32 =
        super::luaopen_x4lan_gate(state, callbacks, count)
}

x4::c_api_function! {
    [] x4gate dll_main(reason: u32, reserved: Opaque) -> i32 = super::dll_main(reason, reserved)
}
