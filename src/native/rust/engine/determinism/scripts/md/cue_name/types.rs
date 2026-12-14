//! The reader, the cue fields and limits, the checks and the path record (C's md/cue_name/types.h).
use core::ffi::{c_int, c_void};

use x4::data::{cue, script};

/// A reader as C passes it (C's npc_reader): 1 when it read `bytes` from `source` into `dest`.
pub type ReadFn = extern "C" fn(*const c_void, *mut c_void, usize) -> c_int;

/// A static cue's own name, a std::string (C's CUE_PATH_NAME).
pub const NAME: usize = cue::OWN_NAME;
/// Its MD script (C's CUE_PATH_SCRIPT).
pub const SCRIPT: usize = cue::MD_SCRIPT;
/// Its parent, 0 for a root (C's CUE_PATH_PARENT).
pub const PARENT: usize = cue::PARENT;
/// Its static cue: itself (C's CUE_PATH_DEF).
pub const DEF: usize = cue::DEFINITION;
/// Its sub-cues by slot {begin, end, capacity} (C's CUE_PATH_SLOTS).
pub const SLOTS: usize = cue::SUB_CUES;
/// The MD script's name, a std::string (C's CUE_PATH_SCRIPT_NAME).
pub const SCRIPT_NAME: usize = script::MD_SCRIPT_NAME;
/// A name of this many bytes or more is refused (C's CUE_PATH_NAME_MAX; static_string).
pub const NAME_MAX: usize = 512;
/// More levels than this: a cycle (C's CUE_PATH_LEVELS; static_depth).
pub const LEVELS: usize = 64;
/// More sub-cue slots than this: an unreadable vector (C's CUE_PATH_SLOT_MAX).
pub const SLOT_MAX: usize = 1_000_000;
/// The script RNG's text buffer; a longer encoded path is refused (C's CUE_PATH_TEXT; static_long).
pub const TEXT: usize = 1024;
/// The FNV-1a 64 offset basis (C's CUE_FNV_BASIS).
pub const FNV_BASIS: u64 = 14_695_981_039_346_656_037;
/// The FNV-1a 64 prime.
pub const FNV_PRIME: u64 = 1_099_511_628_211;
/// The cue-name cache's entries (npc_action's NPC_NAME_LIMIT).
pub const NAME_LIMIT: usize = 512;
/// The cue path of an NPC trace: C's `char out[256]` and its own text buffer.
pub const NPC_TEXT: usize = 256;
/// The module name's buffer in an NPC trace's naming (C's `char module_name[96]`).
pub const MODULE_TEXT: usize = 96;
/// The MD script of the NPC use cases, whose cue names are cached.
pub const NPC_MODULE: &[u8] = b"NPC_UseCases";

/// The checks a path is refused with (C's CUE_PATH_* enum); OK: named.
pub const OK: u32 = 0;
/// The cue's script is unreadable or 0, or the script's name is empty or unreadable (static_script).
pub const BAD_SCRIPT: u32 = 1;
/// A level is not a static MD cue of the same script, or its parent unreadable (static_parent).
pub const BAD_LEVEL: u32 = 2;
/// More than LEVELS levels (static_depth).
pub const TOO_DEEP: u32 = 3;
/// A level's own name unreadable or too long (static_string).
pub const BAD_STRING: u32 = 4;
/// The root has no name (static_root).
pub const NAMELESS_ROOT: u32 = 5;
/// A nameless level absent from its parent's sub-cues, or the vector unreadable (static_slot).
pub const BAD_SLOT: u32 = 6;
/// The encoded text does not fit (static_long).
pub const TOO_LONG: u32 = 7;

/// The path of a static cue, or the check it was refused with and the fields that check read (C's cue_path).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Path {
    /// FNV-1a 64 of the raw text.
    pub key: u64,
    /// The encoded text's length.
    pub length: usize,
    /// The check it was refused with (OK when named).
    pub check: u32,
    /// The levels walked when refused.
    pub depth: u32,
    /// The static cue asked for.
    pub cue: usize,
    /// Its MD script.
    pub script: usize,
    /// The level (or script) the refusal is about.
    pub at: usize,
    /// A nameless level's parent.
    pub parent: usize,
    /// The level's vtable as read.
    pub vtable: usize,
    /// The level's static cue as read.
    pub def: usize,
    /// The level's script as read.
    pub own: usize,
    /// A string's size as its header holds it.
    pub size: u64,
    /// The parent's sub-cue slots.
    pub slots: u32,
    /// The slot search's answer (-1 absent, -2 unreadable).
    pub why: i32,
}
