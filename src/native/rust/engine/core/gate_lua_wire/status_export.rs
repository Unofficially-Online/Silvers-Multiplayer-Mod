//! These four methods return their provider's bytes or nil, with no status-row postprocessing.
use x4::lua::Lua;

use super::c_api;
use crate::core::net::sync_view::TEXT_MAX_BYTES;

/// Give the writer its original buffer size and publish just the bytes it counted.
fn push<const N: usize>(lua: &mut Lua, writer: c_api::Status) -> i32 {
    let mut out = [0; N];
    let n = c_api::status(writer, &mut out);
    if n == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..n]);
    }
    1
}

/// The latest relay verdict, nil until the first one arrives.
pub fn sync_view(lua: &mut Lua) -> i32 {
    push::<{ TEXT_MAX_BYTES + 96 }>(lua, c_api::sync_status)
}

/// The fixed lookahead window.
pub fn lookahead(lua: &mut Lua) -> i32 {
    push::<192>(lua, c_api::window_status)
}

/// The peer links.
pub fn peer(lua: &mut Lua) -> i32 {
    push::<512>(lua, c_api::peer_status)
}

/// The wire crypto state.
pub fn wire_crypto(lua: &mut Lua) -> i32 {
    push::<512>(lua, c_api::crypto_status)
}
