//! The NPC trigger's limits and status codes, the cause row, the execution row, the action context and the cause
//! key (C's npc_trigger/types.h).
use core::ffi::c_char;

use x4::Cell;
use x4::c::Opaque;

use super::c_api::IrqRecord;

/// Execution rows between drains (C's NPC_TRIGGER_LIMIT).
pub const TRIGGER_LIMIT: usize = 4096;
/// Cause rows between drains (C's NPC_CAUSE_LIMIT).
pub const CAUSE_LIMIT: usize = 8192;
/// Cause key slots of one tick (C's NPC_CAUSE_KEYS).
pub const CAUSE_KEYS: usize = 512;
/// Bytes of a row's cue path.
pub const CUE_TEXT: usize = 256;
/// Bytes of an interrupt's script name (interrupt_sample's script).
pub const SCRIPT_TEXT: usize = 96;

/// A key-able cause or execution.
pub const CANDIDATE: u32 = 1;
/// An execution under no fixture interrupt instruction.
pub const AMBIENT: u32 = 2;
/// An interrupt with arguments other than zero.
pub const PARAMETER: u32 = 3;
/// An execution outside its parent's traced action, or inside an execution of another use case.
pub const FOREIGN: u32 = 4;
/// Something the key needs could not be read.
pub const UNREADABLE: u32 = 5;
/// A cause seen more than once with the same key.
pub const AMBIGUOUS: u32 = 6;
/// The interrupt's actor is not one of the fixture's.
pub const ACTOR: u32 = 7;
/// No cause key slot left this tick.
pub const OVERFLOW: u32 = 8;

/// Boot option bit 48: native_gate_npc_diag (the NPC trigger rows).
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// Boot option bit 47: the legacy NPC RNG experiment (kept in each row).
pub const OPTION_LEGACY: u64 = 1 << 47;
/// The session phase in which executions are observed.
pub const PHASE_RUNNING: i32 = 3;
/// Executions nested deeper than this are unreadable.
pub const DEPTH_MAX: u32 = 64;
/// A program counter at or above this is unreadable.
pub const PC_MAX: u64 = 1_048_576;
/// The fixed fixture's actors are 1 ..= this (a dynamic slot is never hashed).
pub const FIXTURE_ACTORS: u32 = 12;
/// npc_cue_name's answer for a cue outside the NPC use cases.
pub const NAMED_FOREIGN: i32 = 2;
/// The cue text before a cue is named.
pub const UNREADABLE_CUE: &[u8] = b"unreadable";
/// The cause key's seed ("FIX_CAU1").
pub const CAUSE_SEED: u64 = 0x4649_585f_4341_5531;
/// The execution path key's seed ("FIX_PAT1").
pub const PATH_SEED: u64 = 0x4649_585f_5041_5431;
/// FNV-1a's 64-bit offset basis (texts).
pub const FNV_OFFSET: u64 = 14_695_981_039_346_656_037;
/// FNV-1a's 64-bit prime.
pub const FNV_PRIME: u64 = 1_099_511_628_211;

/// X4's interpreter run as the observer calls it (C's npc_trigger_fn).
pub type TriggerFn = Option<extern "C" fn(Opaque)>;

/// One fixture interrupt as a cause (C's npc_cause_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Cause {
    /// The interrupt's tick.
    pub tick: u64,
    /// The interrupt row's ordinal.
    pub irq: u64,
    /// The fixture actor, 0 for another.
    pub actor: u64,
    /// The cause key (candidates only).
    pub key: u64,
    /// How often this key was seen this tick.
    pub occurrence: u64,
    /// The script name's FNV-1a hash.
    pub script: u64,
    /// The interrupt's position.
    pub pc: u64,
    /// The interrupt's range start.
    pub begin: u64,
    /// The interrupt's range end.
    pub end: u64,
    /// The interrupt's event.
    pub event: u32,
    /// The interrupt's mode.
    pub mode: u32,
    /// One of the status codes.
    pub status: u32,
}

impl Cause {
    /// C's zeroed row.
    pub const ZERO: Cause = Cause {
        tick: 0,
        irq: 0,
        actor: 0,
        key: 0,
        occurrence: 0,
        script: 0,
        pc: 0,
        begin: 0,
        end: 0,
        event: 0,
        mode: 0,
        status: 0,
    };
}

/// One named MD execution (C's npc_trigger_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Trigger {
    /// The session's tick.
    pub tick: u64,
    /// Executions observed before it, plus one.
    pub ordinal: u64,
    /// The enclosing execution's ordinal, 0 at the top.
    pub parent: u64,
    /// The path key (candidates only).
    pub key: u64,
    /// The cause key of its interrupt.
    pub cause: u64,
    /// The interrupt row's ordinal.
    pub irq: u64,
    /// The interrupt instruction row's ordinal.
    pub step: u64,
    /// The fixture actor.
    pub actor: u64,
    /// The parent action's visit (or the instruction's).
    pub visit: u64,
    /// Its place among the action's children.
    pub child: u64,
    /// The program's shape hash.
    pub program: u64,
    /// The program counter at its start.
    pub pc: u64,
    /// X4's return address (an image offset).
    pub caller: u64,
    /// The parent's path key.
    pub parent_key: u64,
    /// The parent action's program shape.
    pub action_program: u64,
    /// The parent action's position.
    pub action_pc: u64,
    /// The parent action's node type.
    pub action_type: u64,
    /// The parent action's Execute.
    pub action: u64,
    /// The RNG word before the run.
    pub before: u64,
    /// The RNG word after the run.
    pub after: u64,
    /// Actions of this execution read so far.
    pub action_visits: u64,
    /// Nesting depth, 1 at the top.
    pub depth: u32,
    /// One of the status codes.
    pub status: u32,
    /// 1 when the legacy experiment's option is set.
    pub legacy: u32,
    /// The cue's path (C string).
    pub cue: [c_char; CUE_TEXT],
    /// The ExecState (matched by address only).
    pub native_exec: Opaque,
    /// The interrupt row current at its start (matched by address only).
    pub native_irq: *mut IrqRecord,
}

impl Trigger {
    /// C's zeroed row.
    pub const ZERO: Trigger = Trigger {
        tick: 0,
        ordinal: 0,
        parent: 0,
        key: 0,
        cause: 0,
        irq: 0,
        step: 0,
        actor: 0,
        visit: 0,
        child: 0,
        program: 0,
        pc: 0,
        caller: 0,
        parent_key: 0,
        action_program: 0,
        action_pc: 0,
        action_type: 0,
        action: 0,
        before: 0,
        after: 0,
        action_visits: 0,
        depth: 0,
        status: 0,
        legacy: 0,
        cue: [0; CUE_TEXT],
        native_exec: Opaque::NULL,
        native_irq: core::ptr::null_mut(),
    };
}

/// One action of a traced execution, on its caller's stack while the action runs (C's npc_trigger_action_context):
/// the C caller reads it, so every field is a cell.
#[repr(C)]
pub struct ActionContext {
    /// The action context around this one.
    pub previous: Cell<*mut ActionContext>,
    /// The execution the action belongs to (valid contexts only).
    pub owner: Cell<*mut Trigger>,
    /// The owner's action count at this action.
    pub visit: Cell<u64>,
    /// Executions started under this action.
    pub children: Cell<u64>,
    /// The action's program shape.
    pub program: Cell<u64>,
    /// The action's position.
    pub pc: Cell<u64>,
    /// The action's node type.
    pub type_: Cell<u64>,
    /// The action's Execute.
    pub action: Cell<u64>,
    /// 1 when the action was read for its owner.
    pub valid: Cell<u32>,
}
x4::cell_struct!(ActionContext { previous, owner, visit, children, program, pc, type_, action, valid });

impl ActionContext {
    /// C's memset of the context to zero.
    pub fn clear(&self) {
        self.previous.set(core::ptr::null_mut());
        self.owner.set(core::ptr::null_mut());
        self.visit.set(0);
        self.children.set(0);
        self.program.set(0);
        self.pc.set(0);
        self.type_.set(0);
        self.action.set(0);
        self.valid.set(0);
    }
}

/// A cause key slot of this tick (C's npc_cause_key).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CauseKey {
    /// The cause first seen with this key.
    pub cause: Cause,
    /// Its script name (C string).
    pub script: [c_char; SCRIPT_TEXT],
    /// Causes seen with this key; 0 for a free slot.
    pub calls: u64,
}

impl CauseKey {
    /// C's zeroed slot.
    pub const ZERO: CauseKey = CauseKey { cause: Cause::ZERO, script: [0; SCRIPT_TEXT], calls: 0 };
}
