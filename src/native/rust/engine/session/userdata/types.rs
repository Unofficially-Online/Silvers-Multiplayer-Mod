//! The userdata view's constants and X4's string record, in C's types (session/userdata/types.h).

/// The stop reason when an export table entry is no longer ours (UDV_STOP_REASON; docs/LOCKSTEP-REGISTRY.txt).
pub const STOP_REASON: u32 = 147;
/// The longest key kept, with its 0 (UDV_KEY; X4's longest stock key is under 64).
pub const KEY_BYTES: usize = 256;
/// The longest value kept, with its 0 (UDV_VALUE).
pub const VALUE_BYTES: usize = 4096;
/// The join package's documents text at most (UDV_STATE_MAX).
pub const STATE_BYTES: usize = 262_144;
/// The UI exports the view redirects (UDV_EXPORTS).
pub const EXPORTS: usize = 3;
/// A document's children read at most (our own limit against a broken vector).
pub const CHILDREN_MAX: u64 = 65_536;
/// The last simulation key a menu wrote, with its 0 (C's udv_last_sim[64]).
pub const LAST_SIM_BYTES: usize = 64;
/// The status row's buffer (lua_userdata_status's out[768]).
pub const STATUS_BYTES: usize = 768;
/// The documents text's version and first document ("v1|a:").
pub const STATE_HEAD: &[u8] = b"v1|a:";
/// The second document's mark ("|b:").
pub const STATE_SECOND: &[u8] = b"|b:";

/// Keys menus write that some MD script reads (an audit of X4 9.00 with every DLC) (udv_sim_keys).
pub const SIM_KEYS: [&core::ffi::CStr; 3] =
    [c"tutorial_started_from", c"timelines_player_character_macro", c"timelines_hub_player_isfemale"];

/// X4's (MSVC) string record over a text, as X4's set takes it (udv_string_t): the text inline below 16 bytes,
/// else a pointer in the first 8 bytes; the kept C udv_string fills it.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct StringRecord {
    /// The inline text or, from 16 bytes on, the text's pointer (C's union u).
    pub text: [u8; 16],
    /// The text's length.
    pub size: u64,
    /// 15 inline, else the length.
    pub cap: u64,
}

/// One child of a document as read: its name (X4's text) when the name could be read, and whether its value is
/// in the caller's buffer (udv_child's answer).
#[derive(Clone, Copy)]
pub struct ChildRead {
    /// The child's name (X4's char *), None when unreadable.
    pub name: Option<x4::Address>,
    /// The value was read (C's 1).
    pub ok: bool,
}
