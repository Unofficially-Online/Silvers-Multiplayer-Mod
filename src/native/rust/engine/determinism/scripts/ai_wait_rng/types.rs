//! AI wait RNG's constants and records (C: determinism/scripts/ai_wait_rng/types.h) and the mirror of world
//! wait's guard record (determinism/scripts/world_wait.h).
use x4::Cell;
use x4::data::wait_action;

/// The key domain of a restored Wait: "X4LAIWAI" (C's AI_WAIT_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c41_4957_4149;
/// Slots of the per-tick ordinal table, a power of two (C's AI_WAIT_TABLE).
pub const TABLE: usize = 262_144;
/// Slots one ordinal lookup tries before it gives up (C's AI_WAIT_PROBES).
pub const PROBES: usize = 256;
/// Rows of the restore ring (C's AI_WAIT_RING).
pub const RING: usize = 32_768;
/// Slots of the script name table, a power of two (C's AI_WAIT_NAMES).
pub const NAMES: usize = 1_024;
/// Bytes of one script name in the name table, its terminating zero included.
pub const NAME_BYTES: usize = 64;
/// script_rng_steps' answer when the steps are not known (C's UINT32_MAX).
pub const UNKNOWN_STEPS: u32 = u32::MAX;
/// The multiplier that spreads a draw count in the draw set (the golden ratio's 64-bit fraction; ours).
pub const DRAW_SPREAD: u64 = 0x9e37_79b9_7f4a_7c15;

/// One (owner, stream, start) of the current tick and its count (C's ai_wait_slot_t).
#[repr(C)]
pub struct Slot {
    /// The tick the slot was claimed in.
    pub tick: Cell<u64>,
    /// The owner's saved ID.
    pub owner: Cell<u64>,
    /// The script stream (name hash, version, program slot, PC).
    pub stream: Cell<u64>,
    /// The saved action start time's bits.
    pub start: Cell<u64>,
    /// The restores of this triple so far in the tick.
    pub count: Cell<u32>,
    /// 1 while the slot is claimed.
    pub used: Cell<u32>,
}
x4::cell_struct!(Slot { tick, owner, stream, start, count, used });

impl Slot {
    /// A free slot.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            stream: Cell::new(0),
            start: Cell::new(0),
            count: Cell::new(0),
            used: Cell::new(0),
        }
    }
}

/// A script name by its hash, for the rows (C's ai_wait_name_t).
#[repr(C)]
pub struct Name {
    /// The name's hash (0: the slot is free).
    pub hash: Cell<u64>,
    /// The name, cut to 63 bytes, zero-terminated.
    pub name: Cell<[u8; NAME_BYTES]>,
}
x4::cell_struct!(Name { hash, name });

impl Name {
    /// A free name slot.
    pub const fn new() -> Self {
        Self { hash: Cell::new(0), name: Cell::new([0; NAME_BYTES]) }
    }
}

/// The evidence kept per keyed restore (C's ai_wait_row_t).
#[repr(C)]
pub struct RestoreRow {
    /// The tick.
    pub tick: Cell<u64>,
    /// The owner's saved ID.
    pub owner: Cell<u64>,
    /// The script name's hash.
    pub script: Cell<u64>,
    /// The program slot of the blocking action.
    pub slot: Cell<u64>,
    /// The program counter.
    pub pc: Cell<u64>,
    /// The saved action start time's bits.
    pub start: Cell<u64>,
    /// The ordinal of (owner, stream, start) in the tick.
    pub ordinal: Cell<u64>,
    /// The key the word was set to.
    pub key: Cell<u64>,
    /// The thread's own word before the call.
    pub natural: Cell<u64>,
    /// The word when X4's call returned.
    pub exit: Cell<u64>,
    /// The context's wake deadline after the call (f64 bits).
    pub due: Cell<u64>,
    /// The script's saved version.
    pub version: Cell<u32>,
    /// Generator steps from the key to the exit word (UNKNOWN_STEPS when not known).
    pub draws: Cell<u32>,
    /// Generator steps since the thread's previous restore in the tick.
    pub pre: Cell<u32>,
    /// 1 when the restore ran off the frame thread.
    pub thread: Cell<u8>,
}
x4::cell_struct!(RestoreRow {
    tick,
    owner,
    script,
    slot,
    pc,
    start,
    ordinal,
    key,
    natural,
    exit,
    due,
    version,
    draws,
    pre,
    thread
});

impl RestoreRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            script: Cell::new(0),
            slot: Cell::new(0),
            pc: Cell::new(0),
            start: Cell::new(0),
            ordinal: Cell::new(0),
            key: Cell::new(0),
            natural: Cell::new(0),
            exit: Cell::new(0),
            due: Cell::new(0),
            version: Cell::new(0),
            draws: Cell::new(0),
            pre: Cell::new(0),
            thread: Cell::new(0),
        }
    }
}

/// Bytes of the Wait's duration expression record the guard copies.
pub const EXPRESSION_BYTES: usize = wait_action::DURATION_EXPRESSION_SIZE as usize;

/// What world wait's guard read finds about one Wait restore (C's world_wait_guard, filled by
/// world_wait_guard_read; this module reads saved, context, slot, pc, time, version and name).
#[repr(C)]
pub struct WaitGuard {
    /// The WaitAction.
    pub self_: usize,
    /// The ExecState.
    pub exec: usize,
    /// The script value inside the ExecState.
    pub value: usize,
    /// The AI script context.
    pub context: usize,
    /// The context's vtable.
    pub context_vtable: usize,
    /// The context's entity.
    pub entity: usize,
    /// The context's script.
    pub script: usize,
    /// The ExecState's program.
    pub program: usize,
    /// The program's first action.
    pub begin: usize,
    /// The program's end.
    pub end: usize,
    /// The WaitAction's vtable.
    pub vtable: usize,
    /// The context's lifetime ID.
    pub lifetime: u64,
    /// The entity's runtime ID.
    pub runtime: u64,
    /// The entity's saved ID (0: none).
    pub saved: u64,
    /// The program counter.
    pub pc: u64,
    /// The program slot of the blocking action.
    pub slot: u64,
    /// The saved action start time's bits.
    pub time: u64,
    /// The script's saved version.
    pub version: u32,
    /// The script version the action exists since.
    pub since: u32,
    /// The script value's type tag.
    pub tag: u32,
    /// The ExecState's blocking byte.
    pub blocking: u8,
    /// C's padding before listeners.
    pub pad: [u8; 3],
    /// The WaitAction's listeners.
    pub listeners: usize,
    /// The timeout value.
    pub timeout: [u8; 16],
    /// The duration expression record.
    pub expression: [u8; EXPRESSION_BYTES],
    /// The script's name, zero-terminated.
    pub name: [u8; 96],
}

impl WaitGuard {
    /// A zeroed record (world_wait_guard_read clears it again first).
    pub const fn new() -> Self {
        Self {
            self_: 0,
            exec: 0,
            value: 0,
            context: 0,
            context_vtable: 0,
            entity: 0,
            script: 0,
            program: 0,
            begin: 0,
            end: 0,
            vtable: 0,
            lifetime: 0,
            runtime: 0,
            saved: 0,
            pc: 0,
            slot: 0,
            time: 0,
            version: 0,
            since: 0,
            tag: 0,
            blocking: 0,
            pad: [0; 3],
            listeners: 0,
            timeout: [0; 16],
            expression: [0; EXPRESSION_BYTES],
            name: [0; 96],
        }
    }

    /// The script's name up to its terminating zero (the whole buffer when it has none).
    pub fn name_bytes(&self) -> &[u8] {
        let length = self.name.iter().position(|&b| b == 0).unwrap_or(self.name.len());
        &self.name[..length]
    }
}
