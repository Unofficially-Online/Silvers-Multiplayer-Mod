//! The INTERRUPT row, the hooked entry's thunk slot, X4's two function types and the scope records the nested
//! observers keep on our stack (C's interrupt/types.h; tests read the rows field by field).
use x4::Cell;
use x4::c::{Opaque, c_char};
use x4::thunk::Slot;

/// Fixture actors (C's ACTOR_CAPACITY).
pub const ACTOR_CAPACITY: usize = 30;
/// Rows between drains (C's INTERRUPT_LIMIT).
pub const LIMIT: usize = 8192;
/// Thunk slot of the run-range function's original (C's `thunk + 800`); its dispatch is the slot after (+32).
pub const RUN_SLOT: u32 = 800;
/// The run-range function's thunk slot (C's `thunk + 800`).
pub const RUN_THUNK: Slot = Slot::at(RUN_SLOT);
/// A pair's dispatch slot follows its trampoline by this many bytes (C's `thunk + 832` for slot 800).
pub const DISPATCH_STEP: u32 = 32;
/// The bytes of the entry's `jmp rel32` (opcode and displacement).
pub const JUMP_BYTES: usize = 5;
/// The `nop` the patched word carries after its jump (bytes 5 and 6).
pub const NOP: u8 = 0x90;
/// The bytes of a row's script name (C's `char script[96]`, ai_script's text).
pub const SCRIPT_TEXT: usize = 96;
/// A row's kind: an event delivered to the context.
pub const KIND_EVENT: u32 = 0;
/// A row's kind: a run of interrupt handlers.
pub const KIND_RANGE: u32 = 1;
/// npc_pilot_begin's kind for a run-range call.
pub const PILOT_RANGE: u32 = 2;
/// npc_pilot_begin's kind for an event call.
pub const PILOT_EVENT: u32 = 3;
/// The keyed run's seed domain ("AI_INTER").
pub const SEED_DOMAIN: u64 = 0x4149_5f49_4e54_4552;
/// The keyed run's range mix (the golden ratio word): detail = begin * MIX ^ end ^ mode << 63.
pub const RANGE_MIX: u64 = 0x9e37_79b9_7f4a_7c15;
/// Boot options naming the NPC action observer (bits 47 native_gate_npc_rng and 48 native_gate_npc_diag).
pub const OPTIONS_NPC_EXEC: u64 = 422_212_465_065_984;
/// Boot option bit 48 (native_gate_npc_diag): the speech, request and finish observers.
pub const OPTION_NPC_DIAG: u64 = 281_474_976_710_656;
/// Boot option bit 49 (native_gate_npc_deadline): the audio length store and the deadline route.
pub const OPTION_NPC_DEADLINE: u64 = 562_949_953_421_312;
/// The hook DLL that refuses the interrupt hooks (fixed tick).
pub const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");
/// The hook DLL that refuses the interrupt hooks (the old hooks).
pub const HOOKS_DLL: [u16; 19] = wide(b"x4lan_hooks_64.dll\0");
/// The script RNG frame's bytes (C's SCRIPT_RNG_FRAME_BYTES, sizeof(script_rng_frame)).
pub const FRAME_BYTES: usize = 264;

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// X4's run-range function (C's interrupt_fn): exec state, program, begin, end, mode; its answer.
pub type RunFn = extern "C" fn(Opaque, Opaque, u64, u64, u8) -> usize;
/// X4's AIScriptContext::HandleScriptEvent(context) (C's interrupt_event_fn).
pub type EventFn = extern "C" fn(Opaque);

/// One observed run (C's interrupt_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The tick it ran in.
    pub tick: u64,
    /// Rows ever written, this one included.
    pub ordinal: u64,
    /// The run's first program index.
    pub begin: u64,
    /// The run's end index.
    pub end: u64,
    /// The context's variable-stack base.
    pub pc: u64,
    /// The thread's RNG word before the run (after the keyed seed).
    pub rng_before: u64,
    /// The thread's RNG word after the run.
    pub rng_after: u64,
    /// The event's two argument values.
    pub values: [u64; 2],
    /// The run's answer.
    pub result: u64,
    /// The fixture actor (1-based).
    pub actor: u32,
    /// KIND_EVENT or KIND_RANGE.
    pub kind: u32,
    /// The event's keyword ID.
    pub event: u32,
    /// The context's wake mask before the run.
    pub flags_before: u32,
    /// The context's wake mask after the run.
    pub flags_after: u32,
    /// The event's two argument types.
    pub types: [u32; 2],
    /// The run's mode byte.
    pub mode: u32,
    /// The NPC trigger's cause (written by npc_trigger.h).
    pub trigger_cause: u64,
    /// The NPC trigger's occurrence (written by npc_trigger.h).
    pub trigger_occurrence: u64,
    /// The NPC trigger's steps (written by npc_trigger.h).
    pub trigger_steps: u64,
    /// The NPC trigger's status (written by npc_trigger.h).
    pub trigger_status: u32,
    /// The script's name.
    pub script: [c_char; SCRIPT_TEXT],
}

impl Sample {
    /// An empty row (C's memset to 0).
    pub const ZERO: Sample = Sample {
        tick: 0,
        ordinal: 0,
        begin: 0,
        end: 0,
        pc: 0,
        rng_before: 0,
        rng_after: 0,
        values: [0; 2],
        result: 0,
        actor: 0,
        kind: 0,
        event: 0,
        flags_before: 0,
        flags_after: 0,
        types: [0; 2],
        mode: 0,
        trigger_cause: 0,
        trigger_occurrence: 0,
        trigger_steps: 0,
        trigger_status: 0,
        script: [0; SCRIPT_TEXT],
    };
}

/// One run-range call as X4 made it.
#[derive(Clone, Copy)]
pub struct Run {
    /// The ExecState.
    pub exec: Opaque,
    /// Its program.
    pub program: Opaque,
    /// The first program index.
    pub begin: u64,
    /// The end index.
    pub end: u64,
    /// The mode byte.
    pub mode: u8,
}

/// npc_pilot's scope record on our stack, by size only (S34): npc_pilot.h links and fills it.
#[repr(C, align(8))]
pub struct PilotScope(pub Cell<[u8; 64]>);

/// The registry origin's scope record on our stack, by size only (S34): registry_origin.h links and fills it.
#[repr(C, align(8))]
pub struct OriginScope(pub Cell<[u8; 296]>);

/// The script RNG's frame on our stack (C's script_rng_frame by its size; script_rng fills it).
#[repr(C, align(16))]
pub struct FrameScope(pub Cell<[u8; FRAME_BYTES]>);
