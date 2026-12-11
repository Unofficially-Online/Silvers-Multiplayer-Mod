//! The NPC action row (a nested action sample, the naming answer and the cue's path), the cue-name cache entry
//! and the limits (C's npc_action/types.h; nested_action_sample is npc/nested_action.h's).
use core::ffi::{CStr, c_char};

/// Rows between drains (C's NPC_ACTION_LIMIT).
pub const LIMIT: usize = 16384;
/// Entries of the cue-name cache (C's NPC_NAME_LIMIT).
pub const NAME_LIMIT: usize = 512;
/// Bytes of a cue's path text.
pub const CUE_TEXT: usize = 256;
/// Nesting deeper than this is a fault.
pub const DEPTH_MAX: u32 = 64;
/// Boot option bit 48: native_gate_npc_diag.
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// npc_cue_name's answer for an execution outside the NPC use cases.
pub const NAMED_FOREIGN: i32 = 2;
/// The name a row gets when the cue cannot be read.
pub const UNREADABLE: &[u8] = b"unreadable";

/// One script action as the nested action hook samples it (C's nested_action_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal.
    pub ordinal: u64,
    /// The fixture interrupt's ordinal.
    pub interrupt: u64,
    /// The interrupt step's ordinal.
    pub step: u64,
    /// The enclosing row's ordinal (0: none).
    pub parent: u64,
    /// The program's shape hash.
    pub program: u64,
    /// The action's position in the program.
    pub pc: u64,
    /// The program counter after the action.
    pub next: u64,
    /// The node type's image offset.
    pub type_: u64,
    /// The action function's image offset.
    pub action: u64,
    /// The RNG word before the action.
    pub before: u64,
    /// The RNG word after it.
    pub after: u64,
    /// The fixture actor.
    pub actor: u32,
    /// The nesting depth (1: outermost).
    pub depth: u32,
    /// The ExecState's context type.
    pub owner: u32,
    /// The node's chance.
    pub chance: u32,
    /// The ExecState's flags before the action.
    pub flags_before: u32,
    /// Its flags after.
    pub flags_after: u32,
}

/// One NPC lifecycle row (C's npc_action_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Action {
    /// The action as sampled.
    pub state: Sample,
    /// npc_cue_name's answer (0 unreadable, 1 named).
    pub named: u32,
    /// The static cue's path, zero-terminated.
    pub cue: [c_char; CUE_TEXT],
}

impl Action {
    /// An empty row (C's memset).
    pub const ZERO: Action = Action {
        state: Sample {
            tick: 0,
            ordinal: 0,
            interrupt: 0,
            step: 0,
            parent: 0,
            program: 0,
            pc: 0,
            next: 0,
            type_: 0,
            action: 0,
            before: 0,
            after: 0,
            actor: 0,
            depth: 0,
            owner: 0,
            chance: 0,
            flags_before: 0,
            flags_after: 0,
        },
        named: 0,
        cue: [0; CUE_TEXT],
    };
}

/// A cue-name cache entry: a cue definition and its path (C's npc_name_entry; md/cue_name.h fills it).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct NameEntry {
    /// The cue definition (0: free).
    pub definition: usize,
    /// Its path, zero-terminated.
    pub cue: [c_char; CUE_TEXT],
}

impl NameEntry {
    /// A free entry.
    pub const ZERO: NameEntry = NameEntry { definition: 0, cue: [0; CUE_TEXT] };
}

/// X4's cue name getter, the code it calls and the name formatters (the older proof of the cue-name layout):
/// rva, bytes, SHA-256.
pub const LAYOUT_PINS: [(u32, u32, &CStr); 4] = [
    (
        x4::data::cue::function::GET_NAME.rva,
        575,
        c"848956991261f520dc498d466994425ccaee4e413188a70a1244db31b5b7c5bf",
    ),
    (0x1110bf0, 113, c"8c2d5d728f4c7d2d68f2d95b0aa54b2c1f1089f10452cedfa80154256f2f84c1"),
    (
        x4::data::md_script::function::FORMAT_MODULE_NAME.rva,
        472,
        c"67e8b01827bdcb48266391cab6c13218fd49477c2df46e8c1f0b8eae1dba0046",
    ),
    (
        x4::data::value::function::SCRIPT_VALUE_FORMAT_NAME.rva,
        523,
        c"96aefc74eb0a44e1e87407d86e80dab0648cf94197f8b06c7e88dd3cf56185d6",
    ),
];
