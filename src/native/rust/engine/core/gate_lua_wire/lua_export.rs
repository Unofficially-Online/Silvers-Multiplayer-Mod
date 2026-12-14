//! Configuration before the gate starts, or confirmation after the UI reloads.
use x4::lua::Lua;
use x4::{float, math};

use super::c_api;
use crate::core::net::wire::{CLIENTS_MAX, LOOKAHEAD_MAX};

/// Select the protocol and client count. Protocol 3 needs Lua's optional array setter.
pub fn wire(lua: &mut Lua) -> i32 {
    let version = lua.number(1);
    let clients = lua.number(2);
    let valid = math::isfinite(version)
        && math::isfinite(clients)
        && float::floor(version) == version
        && float::floor(clients) == clients
        && (2.0..=3.0).contains(&version)
        && (2.0..=f64::from(CLIENTS_MAX)).contains(&clients)
        && (version == 2.0 || Lua::has_set_index());
    let result = if valid { c_api::configure(float::to_u32_c(version), float::to_u32_c(clients)) } else { 0 };
    lua.push_number(f64::from(result));
    1
}

/// Set a fixed window, including zero to stay on protocol 3.
pub fn lookahead(lua: &mut Lua) -> i32 {
    let ticks = lua.number(1);
    let ok = math::isfinite(ticks)
        && float::floor(ticks) == ticks
        && (0.0..=f64::from(LOOKAHEAD_MAX)).contains(&ticks)
        && Lua::has_set_index()
        && c_api::lookahead(float::to_u32_c(ticks)) != 0;
    lua.push_flag(ok);
    1
}

/// Apply the peer window before the rendezvous port, skipping the latter on failure.
pub fn peer_links(lua: &mut Lua) -> i32 {
    let window = lua.number(1);
    let port = lua.number(2);
    let ok = math::isfinite(window)
        && float::floor(window) == window
        && (-1.0..=f64::from(LOOKAHEAD_MAX)).contains(&window)
        && math::isfinite(port)
        && float::floor(port) == port
        && (0.0..=65534.0).contains(&port)
        && (window >= 0.0 || port == 0.0)
        && c_api::configure_links(float::to_i32_c(window), c_api::used()) != 0
        && c_api::configure_nat(float::to_u32_c(port), c_api::used()) != 0;
    lua.push_flag(ok);
    1
}

/// Forward the non-NULL argument with Lua's full byte length.
pub fn wire_crypto(lua: &mut Lua) -> i32 {
    let (text, length) = c_api::argument(lua, 1);
    lua.push_flag(!text.is_null() && c_api::configure_crypto(text, length) != 0);
    1
}
