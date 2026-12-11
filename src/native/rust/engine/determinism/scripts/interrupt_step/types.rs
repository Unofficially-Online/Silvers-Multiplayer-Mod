//! The INTERRUPT_STEP row, the step function's thunk slot and X4's step function type (C's interrupt_step/types.h;
//! tests read the rows field by field).
use x4::c::Opaque;
use x4::thunk::Slot;

/// Rows between drains (C's INTERRUPT_STEP_LIMIT).
pub const LIMIT: usize = 8192;
/// Thunk slot of the step function's original (C's `thunk + 896`); its dispatch is the slot after (+32).
pub const STEP_SLOT: u32 = 896;
/// The step function's thunk slot (C's `thunk + 896`).
pub const STEP_THUNK: Slot = Slot::at(STEP_SLOT);
/// A pair's dispatch slot follows its trampoline by this many bytes (C's `thunk + 928` for slot 896).
pub const DISPATCH_STEP: u32 = 32;
/// The bytes of the entry's `jmp rel32` (opcode and displacement); bytes 5..7 keep X4's.
pub const JUMP_BYTES: usize = 5;
/// Most program nodes a sane program holds (C's 1048576).
pub const NODES_MAX: usize = 1 << 20;
/// A node type's vtable must leave this many bytes before the image's end (C's `X4P(END) - 32`).
pub const TYPE_ROOM: usize = 32;

/// X4's step function (C's interrupt_step_fn): one instruction of an ExecState.
pub type StepFn = extern "C" fn(Opaque);

/// One observed instruction (C's interrupt_step_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct StepSample {
    /// The tick it ran in.
    pub tick: u64,
    /// Rows ever written, this one included.
    pub ordinal: u64,
    /// The interrupt row it ran in (its ordinal).
    pub parent: u64,
    /// The program counter before the instruction.
    pub pc: u64,
    /// The program counter after it.
    pub next: u64,
    /// The node's type (its vtable) as a 9.00 RVA.
    pub type_rva: u64,
    /// The node's Execute as a 9.00 RVA.
    pub action: u64,
    /// The thread's RNG word before the instruction.
    pub rng_before: u64,
    /// The thread's RNG word after it.
    pub rng_after: u64,
    /// The interrupt row's step count at this row (C's trigger_visit).
    pub trigger_visit: u64,
    /// Children the NPC trigger counted under this row (written by npc_trigger.h).
    pub trigger_children: u64,
    /// The fixture actor (1-based).
    pub actor: u32,
    /// The node's chance.
    pub chance: u32,
    /// The ExecState's flags before.
    pub flags_before: u32,
    /// The ExecState's flags after.
    pub flags_after: u32,
}

impl StepSample {
    /// An empty row (C's memset to 0).
    pub const ZERO: StepSample = StepSample {
        tick: 0,
        ordinal: 0,
        parent: 0,
        pc: 0,
        next: 0,
        type_rva: 0,
        action: 0,
        rng_before: 0,
        rng_after: 0,
        trigger_visit: 0,
        trigger_children: 0,
        actor: 0,
        chance: 0,
        flags_before: 0,
        flags_after: 0,
    };
}
