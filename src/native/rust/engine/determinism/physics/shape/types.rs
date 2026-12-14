//! Shape's numbers, X4's update type and its records (C's shape/types.h).
use x4::c::Opaque;
use x4::thunk::Slot;
use x4::{Address, Cell};

/// The per-slot tables' length (C's ACTOR_CAPACITY, registry's).
pub const ACTOR_CAPACITY: usize = 30;
/// A dock's extra records by role: three known scenes, five native object layers (C's SHAPE_EXTRA_ROLES).
pub const EXTRA_ROLES: usize = 15;
/// Records per actor: a ship's two body records, then a dock's extra roles (C's SHAPE_RECORDS).
pub const RECORDS: usize = 2 + EXTRA_ROLES;
/// The scenes an extra record may live in (main, cutscene, the third).
pub const SCENES: usize = 3;
/// Jolt object layers an extra record may have.
pub const LAYERS: u16 = 5;
/// The docking fixture's docks (actors 13 and 14).
pub const DOCKS: usize = 2;
/// The first dock's actor number.
pub const FIRST_DOCK_ACTOR: u32 = 13;
/// Rows of the SHAPE_LIFETIME ring (C's SHAPE_LIFETIMES).
pub const LIFETIMES: usize = 256;
/// The seed domain of a keyed update: the ASCII text "SHAPE_UP".
pub const DOMAIN: u64 = 0x5348_4150_455f_5550;
/// How far up the parent chain a dock's anchor may be.
pub const ANCHOR_DEPTH: u32 = 16;
/// The thunk slot X4's entry leads to: its copied head is X4's update, its dispatch our hook (C's thunk +
/// 384).
pub const SHAPE_SLOT: Slot = Slot::at(384);
/// The jump that replaces the entry's first byte (`jmp rel32`).
pub const JUMP_REL32: u8 = 0xe9;
/// Bytes of that jump.
pub const JUMP_LENGTH: usize = 5;

/// X4's per-body shape update: (record, flag) (C's shape_fn).
pub type ShapeFn = extern "C" fn(Opaque, u8);

/// One keyed record's last update (C's shape_sample): the UI thread writes it in the frame; SHAPE rows read
/// it. The table keeps it plain; the update writes through `SampleCells`, its view field by field.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The tick of the calls counted.
    pub tick: u64,
    /// Calls in that tick.
    pub calls: u64,
    /// Calls since the start.
    pub total_calls: u64,
    /// The last call's game time, its bits.
    pub time: u64,
    /// The holder's due time before X4's update, its bits.
    pub due_before: u64,
    /// The due time left after the update (and a dock's full cadence), its bits.
    pub due_after: u64,
    /// The due time X4's update left, its bits.
    pub native_due_after: u64,
    /// The thread's word as X4's update began (0 without a word).
    pub rng_before: u64,
    /// The thread's word as X4's update returned.
    pub rng_after: u64,
    /// First refreshes made due for this record.
    pub init_total: u64,
    /// The tick of the last one.
    pub last_init: u64,
    /// X4's flag argument.
    pub flag: u32,
    /// 1 when this call made a new holder due.
    pub initialized: u32,
    /// 1 when a dock's full cadence forced this refresh.
    pub forced: u32,
    /// C's tail padding.
    pub pad: u32,
}

impl Sample {
    /// An empty sample (C's zeroed static).
    pub const ZERO: Self = Self {
        tick: 0,
        calls: 0,
        total_calls: 0,
        time: 0,
        due_before: 0,
        due_after: 0,
        native_due_after: 0,
        rng_before: 0,
        rng_after: 0,
        init_total: 0,
        last_init: 0,
        flag: 0,
        initialized: 0,
        forced: 0,
        pad: 0,
    };
}

/// The same record field by field (the table's entry, or a test's own sample).
#[repr(C)]
pub struct SampleCells {
    /// See `Sample`.
    pub tick: Cell<u64>,
    /// See `Sample`.
    pub calls: Cell<u64>,
    /// See `Sample`.
    pub total_calls: Cell<u64>,
    /// See `Sample`.
    pub time: Cell<u64>,
    /// See `Sample`.
    pub due_before: Cell<u64>,
    /// See `Sample`.
    pub due_after: Cell<u64>,
    /// See `Sample`.
    pub native_due_after: Cell<u64>,
    /// See `Sample`.
    pub rng_before: Cell<u64>,
    /// See `Sample`.
    pub rng_after: Cell<u64>,
    /// See `Sample`.
    pub init_total: Cell<u64>,
    /// See `Sample`.
    pub last_init: Cell<u64>,
    /// See `Sample`.
    pub flag: Cell<u32>,
    /// See `Sample`.
    pub initialized: Cell<u32>,
    /// See `Sample`.
    pub forced: Cell<u32>,
    /// C's tail padding.
    pub pad: Cell<u32>,
}
x4::cell_struct!(SampleCells {
    tick,
    calls,
    total_calls,
    time,
    due_before,
    due_after,
    native_due_after,
    rng_before,
    rng_after,
    init_total,
    last_init,
    flag,
    initialized,
    forced,
    pad
});
const _: () = assert!(size_of::<Sample>() == size_of::<SampleCells>());

/// A holder made due once (C's shape_holder_key): its address and native ID tell a new holder from a recycled
/// address. Local bookkeeping, never hashed.
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct HolderKey {
    /// The holder.
    pub holder: Address,
    /// Its native ID.
    pub id: u64,
}

impl HolderKey {
    /// None yet.
    pub const ZERO: Self = Self { holder: Address::NULL, id: 0 };
}

/// A dock's extra record of one role (scene x layer) and the BodyID it had (C's shape_extra_identity).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExtraIdentity {
    /// The record; NULL: the role is not registered.
    pub record: Address,
    /// Its Jolt BodyID.
    pub body_id: u32,
    /// Times the role got a new body.
    pub replaced: u32,
}

impl ExtraIdentity {
    /// Not registered.
    pub const ZERO: Self = Self { record: Address::NULL, body_id: 0, replaced: 0 };
}

/// What a record held when last seen (C's shape_identity).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Identity {
    /// The record.
    pub record: Address,
    /// Its shape holder.
    pub holder: Address,
    /// Its body's BodyID (u32::MAX without a body).
    pub body_id: u32,
    /// 1 once seen.
    pub present: u32,
    /// The holder's native ID.
    pub holder_id: u64,
}

impl Identity {
    /// Never seen.
    pub const ZERO: Self =
        Self { record: Address::NULL, holder: Address::NULL, body_id: 0, present: 0, holder_id: 0 };
}

/// One SHAPE_LIFETIME row: a record's identity before and after a change (C's shape_lifetime).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Lifetime {
    /// The tick.
    pub tick: u64,
    /// The row's ordinal since the start.
    pub ordinal: u64,
    /// The holder's due time when seen, its bits.
    pub due_before: u64,
    /// The actor.
    pub actor: u32,
    /// The record.
    pub which: u32,
    /// 1 when the holder was made due before.
    pub seen: u32,
    /// 1 when this call made it due.
    pub initialized: u32,
    /// The identity before.
    pub before: Identity,
    /// The identity after.
    pub after: Identity,
}

impl Lifetime {
    /// An empty row (C's memset).
    pub const ZERO: Self = Self {
        tick: 0,
        ordinal: 0,
        due_before: 0,
        actor: 0,
        which: 0,
        seen: 0,
        initialized: 0,
        before: Identity::ZERO,
        after: Identity::ZERO,
    };
}
