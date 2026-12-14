//! HUD boxes' numbers: the chunk's marker and room, the Lua constants, the bounds, and X4's function table.
use core::ffi::{CStr, c_int};

use x4::c::Opaque;

/// The marker the chunk leaves in the target system's environment, and that arming looks for in it (HBOX_MARKER).
pub const MARKER: &CStr = c"X4LAN_HBOX";
/// The registry key that keeps the sentinel (HBOX_SENTINEL).
pub const SENTINEL: &CStr = c"X4LAN_HBOX_STATE";
/// The chunk's room, its NUL included (HBOX_CHUNK_MAX).
pub const CHUNK_BYTES: usize = 8192;
/// LUA_REGISTRYINDEX of Lua 5.1 (HBOX_REGISTRY).
pub const REGISTRY: c_int = -10000;
/// luaL_ref's answer for no reference (HBOX_NOREF).
pub const NO_REF: c_int = -2;
/// lua_type's answer for a function (HBOX_TFUNCTION).
pub const LUA_TFUNCTION: c_int = 6;
/// lua_type's answer for a number (player_colours' PCOL_LUA_TNUMBER).
pub const LUA_TNUMBER: c_int = 3;
/// lua_type's answer for a table (player_colours' PCOL_LUA_TTABLE).
pub const LUA_TTABLE: c_int = 5;
/// The values X4LAN_BOXES returns (HBOX_RESULTS).
pub const RESULTS: c_int = 12;
/// At most this many scenes in the scene manager (HBOX_SCENES_MAX).
pub const SCENES_MAX: u64 = 256;
/// LuaJIT's lua_State up to its top (GC64: base +0x20, top +0x28): what gettop reads (HBOX_STATE_HEAD).
pub const STATE_HEAD: usize = 0x30;
/// The caller record's room for the Lua debug calls: player_colours' pcol_debug fits (HBOX_DEBUG_BYTES).
pub const DEBUG_BYTES: usize = 320;
/// The error text's room (`char hbox_error[96]`).
pub const ERROR_BYTES: usize = 96;
/// The most bytes of Lua's message kept in the error text.
pub const ERROR_KEPT: usize = 80;
/// A move this many pixels wide counts as big.
pub const MOVE_BIG: f64 = 10.0;
/// A gap between the step's placement and this frame's this many pixels wide counts as big.
pub const GAP_BIG: f64 = 5.0;

/// X4's scene update and the camera's pre-pass, each taking its object (C's hbox_functions; resolved at the first
/// frame, the tests put their own in).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Functions {
    /// Anark::CScene slot 5: the presentation's dirty elements into the scene's nodes and the draw lists.
    pub update: Option<extern "C" fn(Opaque)>,
    /// The camera's pre-pass: its view matrices emptied.
    pub blocks: Option<extern "C" fn(Opaque)>,
}
