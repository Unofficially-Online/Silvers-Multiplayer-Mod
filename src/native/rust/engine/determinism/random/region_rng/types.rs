//! Region RNG's constants and records.

/// The key's domain, "X4LREGIN" (C's REGION_RNG_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c52_4547_494e;
/// DamageFields followed per region; the rest are counted (C's REGION_RNG_FIELD_CAP).
pub const FIELD_CAP: usize = 8;
/// The longest field vector read (C's REGION_RNG_FIELD_MAX).
pub const FIELD_MAX: usize = 256;
/// Entries of the per-tick ordinal table (C's REGION_RNG_TABLE).
pub const TABLE: usize = 1024;
/// Entries tried for one region (C's REGION_RNG_PROBES).
pub const PROBES: usize = 128;
/// Rows kept in the ring (C's REGION_RNG_RING).
pub const RING: usize = 4096;
/// Entries of the field walk's memo, two ways a set (C's REGION_RNG_MEMO).
pub const MEMO: usize = 4096;
/// The memo hash's start, "RGNMEMO1".
pub const MEMO_SEED: u64 = 0x5247_4e4d_454d_4f31;
/// Mode: the same keys and rows, the word untouched (C's REGION_RNG_OBSERVE).
pub const OBSERVE: i32 = 0;
/// Mode: the region's Move runs on its keyed word (C's REGION_RNG_KEY).
pub const KEY: i32 = 1;
/// The boot phase whose frames are admitted (C's `boot_phase != 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// script_rng_steps' answer when the steps are not known.
pub const UNKNOWN_DRAWS: u32 = u32::MAX;

/// One region's Moves in the current tick (C's region_rng_slot_t); a slot of an older epoch is empty.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct OrdinalSlot {
    /// The region's saved ID.
    pub saved: u64,
    /// Its Moves so far this tick.
    pub count: u32,
    /// The tick's epoch the slot belongs to.
    pub epoch: u32,
}
x4::plain_struct!(OrdinalSlot { saved, count, epoch });

impl OrdinalSlot {
    /// An empty slot.
    pub const ZERO: Self = Self { saved: 0, count: 0, epoch: 0 };
}

/// A DamageField of a region (C's region_rng_field_t): its address, its place in the vector, its last and due
/// times as double bits.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Field {
    /// The field's address.
    pub field: usize,
    /// Its last pass time's bits.
    pub last: u64,
    /// Its next pass time's bits.
    pub due: u64,
    /// Its index in the region's field vector.
    pub index: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Field { field, last, due, index, pad });

impl Field {
    /// No field.
    pub const ZERO: Self = Self { field: 0, last: 0, due: 0, index: 0, pad: [0; 4] };
}

/// One row per DamageField pass (C's region_rng_row_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PassRow {
    /// The tick.
    pub tick: u64,
    /// The region's saved ID.
    pub region: u64,
    /// The region's Move ordinal in the tick.
    pub ordinal: u64,
    /// The keyed word.
    pub key: u64,
    /// The word the Move started on.
    pub word: u64,
    /// The word the Move left.
    pub exit: u64,
    /// This pass's time bits.
    pub last: u64,
    /// The next pass's time bits.
    pub due: u64,
    /// The old due time's bits.
    pub prior: u64,
    /// Generator steps in the Move (UNKNOWN_DRAWS when not known).
    pub draws: u32,
    /// The field's index in the vector.
    pub field: u32,
    /// 1 when the Move ran on the keyed word.
    pub seeded: u8,
    /// 1 when the region has a saved ID.
    pub mapped: u8,
    /// C's tail padding.
    pub pad: [u8; 6],
}
x4::plain_struct!(PassRow {
    tick,
    region,
    ordinal,
    key,
    word,
    exit,
    last,
    due,
    prior,
    draws,
    field,
    seeded,
    mapped,
    pad
});

impl PassRow {
    /// An empty row.
    pub const ZERO: Self = Self {
        tick: 0,
        region: 0,
        ordinal: 0,
        key: 0,
        word: 0,
        exit: 0,
        last: 0,
        due: 0,
        prior: 0,
        draws: 0,
        field: 0,
        seeded: 0,
        mapped: 0,
        pad: [0; 6],
    };
}

/// The sums of one tick, compared between clients in the status row (C's region_rng_tally).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Tally {
    /// The tick.
    pub tick: u64,
    /// Moves scoped.
    pub calls: u64,
    /// Moves on a keyed word.
    pub keyed: u64,
    /// DamageField passes.
    pub passes: u64,
    /// Generator steps.
    pub draws: u64,
    /// Sum of the keys' mixes.
    pub keyset: u64,
    /// Sum of the passes' mixes.
    pub dueset: u64,
    /// 1 while this is the current tick's tally.
    pub open: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Tally { tick, calls, keyed, passes, draws, keyset, dueset, open, pad });

impl Tally {
    /// An empty tally (C's memset).
    pub const ZERO: Self =
        Self { tick: 0, calls: 0, keyed: 0, passes: 0, draws: 0, keyset: 0, dueset: 0, open: 0, pad: [0; 4] };
}

/// A region's remembered field walk (C's region_rng_memo_t): same place, length and pointers hold the same
/// fields, whose vtables are checked again.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Memo {
    /// The region's address (0: a free way).
    pub region: usize,
    /// The field vector's first element's address.
    pub begin: usize,
    /// The mix of the vector's length and pointers.
    pub hash: u64,
    /// The vector's length.
    pub n: u32,
    /// DamageFields followed.
    pub found: u32,
    /// DamageFields past the cap.
    pub overflow: u32,
    /// The followed fields' indexes in the vector.
    pub index: [u16; FIELD_CAP],
    /// Tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Memo { region, begin, hash, n, found, overflow, index, pad });

impl Memo {
    /// A free way (C's memset).
    pub const ZERO: Self = Self {
        region: 0,
        begin: 0,
        hash: 0,
        n: 0,
        found: 0,
        overflow: 0,
        index: [0; FIELD_CAP],
        pad: [0; 4],
    };
}
