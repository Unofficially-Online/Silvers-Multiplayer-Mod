//! The NPC pilot's saved pilot, limits, context token, row and scope record (C's npc_pilot/types.h), with the
//! provenance guard and the interrupt origin records it shares with its neighbours.
use core::ffi::c_char;

use x4::Cell;

/// The one pilot watched: its saved ID in the census fixture save (C's NPC_PILOT_SAVED).
pub const SAVED: u64 = 0x976ab;
/// Rows between drains (C's NPC_PILOT_LIMIT).
pub const LIMIT: usize = 4096;
/// Context tokens (C's NPC_PILOT_CONTEXTS).
pub const CONTEXTS: usize = 1024;
/// Nested runs deeper than this are not written (C's NPC_PILOT_DEPTH).
pub const DEPTH: u32 = 64;
/// Bytes of a row's script names.
pub const SCRIPT_TEXT: usize = 288;
/// Bytes of a row's parent name.
pub const PARENT_TEXT: usize = 256;

/// Boot option bit 48: native_gate_npc_diag.
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// The session phase in which runs are observed.
pub const PHASE_RUNNING: i32 = 3;
/// The kind of an event call: its context is given, there is no ExecState.
pub const KIND_EVENT: u32 = 3;

/// begin's answer: no row.
pub const NOT_ENTERED: i32 = 0;
/// begin's answer: a row was opened.
pub const ENTERED: i32 = 1;
/// begin's answer: nested too deep (counted, closed by end).
pub const NESTED_TOO_DEEP: i32 = 2;

/// Row error: a read at the start failed.
pub const ERROR_READ: u32 = 1;
/// Row error: a value changed while the start was read.
pub const ERROR_CHANGED: u32 = 2;
/// Row error: the parent could not be read whole.
pub const ERROR_PARENT: u32 = 4;
/// Row error: the scope closed out of order, without its RNG word or in another tick.
pub const ERROR_SCOPE: u32 = 8;

/// Parent kind: a cue.
pub const PARENT_CUE: u32 = 1;
/// Parent kind: an AI script context.
pub const PARENT_AI: u32 = 2;
/// Parent kind: something else.
pub const PARENT_OTHER: u32 = 3;
/// Parent status: X4's current run is the one our bracket names.
pub const PARENT_OURS: u32 = 1;
/// Parent status: X4's own, not covered by our bracket.
pub const PARENT_NATIVE: u32 = 2;
/// Parent status: its guard could not be read.
pub const PARENT_UNREADABLE: u32 = 3;

/// After status: the context and its entity are the same, the end read.
pub const AFTER_SAME: u32 = 1;
/// After status: the context's ID changed (retired).
pub const AFTER_RETIRED: u32 = 2;
/// After status: the ExecState holds another context (retired).
pub const AFTER_MOVED: u32 = 3;
/// After status: a read failed or changed while read.
pub const AFTER_UNREADABLE: u32 = 4;
/// After status: the entity or its ID changed.
pub const AFTER_ENTITY: u32 = 5;

/// One context token (C's npc_pilot_context).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Context {
    /// The context's address.
    pub context: usize,
    /// Its ID.
    pub id: u64,
    /// Its token: its place in the table from 1.
    pub token: u64,
}

impl Context {
    /// C's zeroed entry.
    pub const ZERO: Context = Context { context: 0, id: 0, token: 0 };
}

/// What a caller address resolved to (C's interrupt_origin; interrupt writes it into the open row).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct IrqOrigin {
    /// The address's 9.00 RVA.
    pub raw: u64,
    /// The portable caller.
    pub caller: u64,
    /// How it was told.
    pub source: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(IrqOrigin { raw, caller, source, pad });

/// One run of the pilot (C's npc_pilot_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The tick it began in.
    pub tick: u64,
    /// The tick it ended in.
    pub end_tick: u64,
    /// Its ordinal among every run written.
    pub ordinal: u64,
    /// The ordinal of the run it is nested in, 0 at the top.
    pub nest: u64,
    /// The sequence number of its start.
    pub enter: u64,
    /// The sequence number of its end.
    pub exit: u64,
    /// Its context's token.
    pub context: u64,
    /// The position before the run.
    pub pc_before: u64,
    /// The position after it.
    pub pc_after: u64,
    /// The RNG word before the run.
    pub rng_before: u64,
    /// The RNG word after it.
    pub rng_after: u64,
    /// The range's start.
    pub begin: u64,
    /// The range's end.
    pub end: u64,
    /// The parent's saved ID (an AI parent).
    pub parent_saved: u64,
    /// The parent's position.
    pub parent_pc: u64,
    /// The parent's caller, when our bracket names it.
    pub parent_caller: u64,
    /// The interrupt's caller (written by interrupt).
    pub irq_origin: IrqOrigin,
    /// 1 interpreter, 2 run range, 3 event.
    pub kind: u32,
    /// Its nesting depth from 1.
    pub depth: u32,
    /// The run range's mode.
    pub mode: u32,
    /// The context's event ID.
    pub event: u32,
    /// The type tags of the event's first two values.
    pub types: [u32; 2],
    /// The wake mask before the run.
    pub flags_before: u32,
    /// The wake mask after it.
    pub flags_after: u32,
    /// ERROR_* bits.
    pub errors: u32,
    /// AFTER_* status.
    pub after_status: u32,
    /// 1 once the run returned.
    pub returned: u32,
    /// PARENT_CUE, PARENT_AI or PARENT_OTHER.
    pub parent_kind: u32,
    /// PARENT_OURS, PARENT_NATIVE or PARENT_UNREADABLE.
    pub parent_status: u32,
    /// 1 when X4's current ExecState is this run's own.
    pub parent_self: u32,
    /// The parent caller's source.
    pub parent_caller_source: u32,
    /// The script's name before the run (C string).
    pub script: [c_char; SCRIPT_TEXT],
    /// The script's name after it (C string).
    pub script_after: [c_char; SCRIPT_TEXT],
    /// The parent's name (C string).
    pub parent_name: [c_char; PARENT_TEXT],
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Sample {
    tick,
    end_tick,
    ordinal,
    nest,
    enter,
    exit,
    context,
    pc_before,
    pc_after,
    rng_before,
    rng_after,
    begin,
    end,
    parent_saved,
    parent_pc,
    parent_caller,
    irq_origin,
    kind,
    depth,
    mode,
    event,
    types,
    flags_before,
    flags_after,
    errors,
    after_status,
    returned,
    parent_kind,
    parent_status,
    parent_self,
    parent_caller_source,
    script,
    script_after,
    parent_name,
    pad
});

impl Sample {
    /// C's zeroed row.
    pub const ZERO: Sample = Sample {
        tick: 0,
        end_tick: 0,
        ordinal: 0,
        nest: 0,
        enter: 0,
        exit: 0,
        context: 0,
        pc_before: 0,
        pc_after: 0,
        rng_before: 0,
        rng_after: 0,
        begin: 0,
        end: 0,
        parent_saved: 0,
        parent_pc: 0,
        parent_caller: 0,
        irq_origin: IrqOrigin { raw: 0, caller: 0, source: 0, pad: [0; 4] },
        kind: 0,
        depth: 0,
        mode: 0,
        event: 0,
        types: [0; 2],
        flags_before: 0,
        flags_after: 0,
        errors: 0,
        after_status: 0,
        returned: 0,
        parent_kind: 0,
        parent_status: 0,
        parent_self: 0,
        parent_caller_source: 0,
        script: [0; SCRIPT_TEXT],
        script_after: [0; SCRIPT_TEXT],
        parent_name: [0; PARENT_TEXT],
        pad: [0; 4],
    };
}

/// A run's scope record on its caller's stack (C's npc_pilot_scope): interrupt, npc_rng and the tests hold
/// it.
#[repr(C)]
pub struct Scope {
    /// The scope around this one.
    pub previous: Cell<*mut Scope>,
    /// Its row.
    pub sample: Cell<*mut Sample>,
    /// The AI script context.
    pub context: Cell<usize>,
    /// The ExecState (0 for an event).
    pub exec: Cell<usize>,
    /// The ExecState's context value (the context's script ref).
    pub value: Cell<usize>,
    /// The context's entity.
    pub entity: Cell<usize>,
    /// The context's ID.
    pub id: Cell<u64>,
    /// The entity's runtime ID.
    pub entity_id: Cell<u64>,
}
x4::cell_struct!(Scope { previous, sample, context, exec, value, entity, id, entity_id });

impl Scope {
    /// C's memset of the scope to zero.
    pub fn clear(&self) {
        self.previous.set(core::ptr::null_mut());
        self.sample.set(core::ptr::null_mut());
        self.context.set(0);
        self.exec.set(0);
        self.value.set(0);
        self.entity.set(0);
        self.id.set(0);
        self.entity_id.set(0);
    }
}

/// An ExecState's owner as npc_provenance reads it (C's npc_provenance_guard, filled and compared by its
/// functions).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Guard {
    /// The ExecState.
    pub exec: usize,
    /// Its context value.
    pub value: usize,
    /// The owner (a cue or an AI script context).
    pub context: usize,
    /// The owner's ID.
    pub id: u64,
    /// The context value's type tag.
    pub tag: u32,
    /// C's tail padding (zero: the guard is compared whole).
    pub pad: [u8; 4],
}

x4::plain_struct!(Guard { exec, value, context, id, tag, pad });

impl Guard {
    /// C's zeroed guard.
    pub const ZERO: Guard = Guard { exec: 0, value: 0, context: 0, id: 0, tag: 0, pad: [0; 4] };
}
