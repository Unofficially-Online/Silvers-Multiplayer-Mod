//! The experiment's limits, row and key, the option bits and the patch's shape (C's npc_rng/types.h).
use core::ffi::c_char;

use x4::Cell;

/// Rows between drains (C's NPC_EXEC_LIMIT).
pub const LIMIT: usize = 4096;
/// Entries of the key table (C's NPC_EXEC_KEYS).
pub const KEYS: usize = 512;
/// Bytes of a cue's path text.
pub const CUE_TEXT: usize = 256;
/// Nesting deeper than this counts as a failure.
pub const DEPTH_MAX: u32 = 64;
/// A program counter at or above this is not keyed.
pub const PC_LIMIT: u64 = 1_048_576;
/// npc_cue_name's answer for an execution outside the NPC use cases.
pub const NAMED_FOREIGN: i32 = 2;
/// Boot option bit 47: native_gate_npc_rng (the keyed execution experiment).
pub const OPTION_NPC_RNG: u64 = 1 << 47;
/// Boot option bit 48: native_gate_npc_diag (the trigger, pilot and provenance observers).
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// The session phase in which the experiment runs.
pub const PHASE_RUNNING: i32 = 3;
/// The experiment's seed domain ("NPC_EXEC").
pub const SEED_DOMAIN: u64 = u64::from_be_bytes(*b"NPC_EXEC");
/// FNV-1a's 64-bit offset basis (the cue text's hash).
pub const FNV_OFFSET: u64 = 14_695_981_039_346_656_037;
/// FNV-1a's 64-bit prime.
pub const FNV_PRIME: u64 = 1_099_511_628_211;
/// The interpreter entry's thunk slot (x4/thunk_emit.h: THUNK_PAIR, X4's copied prologue then a dispatch jump).
pub const RUN_THUNK: x4::thunk::Slot = x4::thunk::Slot::at(1088);
/// The pair's dispatch jump, 32 bytes into the slot (C's `thunk + 1120`).
pub const DISPATCH_STEP: usize = 32;
/// Bytes of `jmp rel32` at the entry.
pub const JUMP_BYTES: usize = 5;
/// Bytes of ExecState_Run as pinned (the fact's size).
pub const RUN_BYTES: usize = 303;
/// Bytes of nested_action's patched word.
pub const NESTED_WORD_BYTES: usize = 16;

/// One keyed execution of the experiment (C's npc_exec_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExecSample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal.
    pub ordinal: u64,
    /// The enclosing row's ordinal (0: none).
    pub parent: u64,
    /// The key's value.
    pub key: u64,
    /// The key's call count this tick.
    pub call: u64,
    /// The program's shape hash.
    pub program: u64,
    /// The program counter at entry.
    pub pc: u64,
    /// The RNG word before.
    pub before: u64,
    /// The keyed word the run got.
    pub scoped: u64,
    /// The RNG word after the run.
    pub after: u64,
    /// The RNG word put back.
    pub restored: u64,
    /// The nesting depth (1: outermost).
    pub depth: u32,
    /// The cue's path, zero-terminated.
    pub cue: [c_char; CUE_TEXT],
}

impl ExecSample {
    /// An empty row (C's memset).
    pub const ZERO: ExecSample = ExecSample {
        tick: 0,
        ordinal: 0,
        parent: 0,
        key: 0,
        call: 0,
        program: 0,
        pc: 0,
        before: 0,
        scoped: 0,
        after: 0,
        restored: 0,
        depth: 0,
        cue: [0; CUE_TEXT],
    };
}

/// One key of the experiment's table (C's npc_exec_key).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExecKey {
    /// The key's value (0: free).
    pub key: u64,
    /// The program's shape hash.
    pub program: u64,
    /// The program counter.
    pub pc: u64,
    /// The tick of the last call.
    pub tick: u64,
    /// Calls in that tick.
    pub calls: u64,
    /// The cue's path, zero-terminated.
    pub cue: [c_char; CUE_TEXT],
}

impl ExecKey {
    /// A free key (C's zeroed table).
    pub const ZERO: ExecKey = ExecKey { key: 0, program: 0, pc: 0, tick: 0, calls: 0, cue: [0; CUE_TEXT] };
}

/// The script RNG's frame on our stack (C's script_rng_frame by its size, SCRIPT_RNG_FRAME_BYTES as interrupt
/// checks it; script_rng fills it).
#[repr(C, align(16))]
pub struct FrameScope(pub Cell<[u8; 264]>);
