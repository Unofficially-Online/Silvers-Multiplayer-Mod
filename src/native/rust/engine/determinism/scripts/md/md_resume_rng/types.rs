//! MD resume RNG's constants and records (C: determinism/scripts/md/md_resume_rng/types.h) and the mirror of
//! the script RNG's identity record (determinism/scripts/md/script_rng/types.h).
use x4::Cell;

/// The key domain of a resumed cue delay: "X4LMDRES" (C's MD_RESUME_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c4d_4452_4553;
/// Slots of the per-tick ordinal table, a power of two (C's MD_RESUME_TABLE).
pub const TABLE: usize = 4_096;
/// Slots one ordinal lookup tries before it gives up (C's MD_RESUME_PROBES).
pub const PROBES: usize = 128;
/// Rows of the draw ring (C's MD_RESUME_RING).
pub const RING: usize = 1_024;
/// Bytes of a cue name in a row and in the identity, its terminating zero included.
pub const NAME_BYTES: usize = 64;
/// script_rng_steps' answer when the steps are not known (C's UINT32_MAX).
pub const UNKNOWN_STEPS: u32 = u32::MAX;
/// The multiplier that spreads a draw count in the draw set (the golden ratio's 64-bit fraction; ours).
pub const DRAW_SPREAD: u64 = 0x9e37_79b9_7f4a_7c15;

/// The script RNG's identity kind of an MD cue (C's SCRIPT_RNG_MD).
pub const KIND_MD: u32 = 2;
/// script_rng_md's answer: named (C's SR_OK).
pub const REASON_OK: u32 = 0;
/// script_rng_md's answer: unreadable (C's SR_UNREADABLE).
pub const REASON_UNREADABLE: u32 = 1;
/// script_rng_md's answer: a cue whose path is refused (C's SR_UNNAMED).
pub const REASON_UNNAMED: u32 = 3;

/// X4's cue delay evaluator: (cue, delay slot) -> seconds (C's md_resume_fn).
pub type EvaluateFn = extern "C" fn(x4::c::Opaque, u64) -> f64;

/// One (owner, slot, activation) of the current tick and its count (C's md_resume_slot_t).
#[repr(C)]
pub struct Slot {
    /// The tick the slot was claimed in.
    pub tick: Cell<u64>,
    /// The cue path's hash (0: unnamed).
    pub owner: Cell<u64>,
    /// The delay slot.
    pub slot: Cell<u64>,
    /// The saved activation time's bits.
    pub activation: Cell<u64>,
    /// The draws of this triple so far in the tick.
    pub count: Cell<u32>,
    /// 1 while the slot is claimed.
    pub used: Cell<u32>,
}
x4::cell_struct!(Slot { tick, owner, slot, activation, count, used });

impl Slot {
    /// A free slot.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            slot: Cell::new(0),
            activation: Cell::new(0),
            count: Cell::new(0),
            used: Cell::new(0),
        }
    }

    /// Free the slot (C's memset of the table).
    pub fn clear(&self) {
        self.tick.set(0);
        self.owner.set(0);
        self.slot.set(0);
        self.activation.set(0);
        self.count.set(0);
        self.used.set(0);
    }
}

/// The evidence kept per keyed draw (C's md_resume_row_t).
#[repr(C)]
pub struct DrawRow {
    /// The tick.
    pub tick: Cell<u64>,
    /// The cue path's hash (0: unnamed).
    pub owner: Cell<u64>,
    /// The delay slot.
    pub slot: Cell<u64>,
    /// The saved activation time's bits.
    pub activation: Cell<u64>,
    /// The ordinal of (owner, slot, activation) in the tick.
    pub ordinal: Cell<u64>,
    /// The key the word was set to.
    pub key: Cell<u64>,
    /// The thread's word before the call.
    pub natural: Cell<u64>,
    /// The word when X4's call returned.
    pub exit: Cell<u64>,
    /// The delay's bits.
    pub delay: Cell<u64>,
    /// Generator steps of the call (UNKNOWN_STEPS: not known).
    pub draws: Cell<u32>,
    /// 1: the cue's path was refused.
    pub unnamed: Cell<u8>,
    /// 1: the draw ran off the frame thread.
    pub thread: Cell<u8>,
    /// The cue's name, zero-terminated (empty when unnamed).
    pub name: Cell<[u8; NAME_BYTES]>,
}
x4::cell_struct!(DrawRow {
    tick,
    owner,
    slot,
    activation,
    ordinal,
    key,
    natural,
    exit,
    delay,
    draws,
    unnamed,
    thread,
    name
});

impl DrawRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            slot: Cell::new(0),
            activation: Cell::new(0),
            ordinal: Cell::new(0),
            key: Cell::new(0),
            natural: Cell::new(0),
            exit: Cell::new(0),
            delay: Cell::new(0),
            draws: Cell::new(0),
            unnamed: Cell::new(0),
            thread: Cell::new(0),
            name: Cell::new([0; NAME_BYTES]),
        }
    }
}

/// The script RNG's identity of one owner (C's script_rng_identity; script_rng_md fills it for a cue).
#[repr(C)]
pub struct Identity {
    /// The owner's key: the cue path's hash.
    pub owner: u64,
    /// The script's key.
    pub script: u64,
    /// The program's key.
    pub program: u64,
    /// More of the key.
    pub detail: u64,
    /// The stream.
    pub stream: u64,
    /// The object asked about: the cue.
    pub local: usize,
    /// The owner kind (KIND_MD).
    pub kind: u32,
    /// 1: an instance of a static cue.
    pub instance: u32,
    /// 1: the owner is a created ID.
    pub created: u32,
    /// The owner's name, zero-terminated.
    pub name: [u8; NAME_BYTES],
    /// The record's tail padding, zero as C's memset leaves it.
    pub pad: u32,
}

impl Identity {
    /// The record of a cue at `local`, the rest zero (C's memset, then kind and local).
    pub const fn of_cue(local: usize) -> Self {
        Self {
            owner: 0,
            script: 0,
            program: 0,
            detail: 0,
            stream: 0,
            local,
            kind: KIND_MD,
            instance: 0,
            created: 0,
            name: [0; NAME_BYTES],
            pad: 0,
        }
    }
}
